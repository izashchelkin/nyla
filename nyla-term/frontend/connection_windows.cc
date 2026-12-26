static void
InitTransport(connection_transport* Transport)
{
    *Transport = connection_transport{};
    Transport->Pipe = INVALID_HANDLE_VALUE;
}

static bool
TransportConnected(connection_transport* Transport)
{
    return Transport->Pipe && Transport->Pipe != INVALID_HANDLE_VALUE;
}

static void
TransportDisconnect(connection_transport* Transport)
{
    if (TransportConnected(Transport)) {
        ClosePipeIo(Transport->Pipe, &Transport->Read);
        ClosePipeIo(Transport->Pipe, &Transport->Write);
        CloseHandle(Transport->Pipe);
    }

    if (Transport->Server)
        CloseHandle(Transport->Server);

    InitTransport(Transport);
}

static bool
TransportConnect(connection_transport* Transport, const char* Path)
{
    bool Connected = TransportConnected(Transport);
    DASSERT(!Connected);
    wchar_t Wide[256];
    char Prefix[128];
    if (!PipePrefix(Prefix, sizeof(Prefix)) || strncmp(Path, Prefix, strlen(Prefix)) ||
        Path[strlen(Prefix)] != '-' || !WidePath(Path, Wide, COUNT(Wide))) {
        errno = EINVAL;

        return false;
    }

    HANDLE Pipe = CreateFileW(Wide, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED |
                               SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
    if (Pipe == INVALID_HANDLE_VALUE) {
        WindowsError(GetLastError());

        return false;
    }

    ULONG Pid = 0;
    HANDLE Server = GetNamedPipeServerProcessId(Pipe, &Pid) ? OpenProcess(PROCESS_DUP_HANDLE, false, Pid) : nullptr;
    if (!Server) {
        CloseHandle(Pipe);
        errno = EACCES;

        return false;
    }

    Transport->Pipe = Pipe;
    Transport->Server = Server;

    return true;
}

static int32_t
TransportWrite(connection_transport* Transport, uint8_t* Bytes, uint32_t Size)
{
    return PipeTransfer(Transport->Pipe, &Transport->Write, Bytes, Size, true);
}

static int32_t
TransportRead(connection_transport* Transport, alloc* Scratch, uint8_t* Bytes, uint32_t Size)
{
    return PipeTransfer(Transport->Pipe, &Transport->Read, Bytes, Size, false);
}

static int32_t
TransportReadResponse(connection_transport* Transport, alloc* Scratch, uint8_t* Bytes, uint32_t Size)
{
    while (Transport->HandleBytes < sizeof(Transport->SharedHandle)) {
        int32_t Count = TransportRead(Transport, Scratch, (uint8_t*)&Transport->SharedHandle + Transport->HandleBytes,
                                      (uint32_t)sizeof(Transport->SharedHandle) - Transport->HandleBytes);
        if (Count <= 0)
            return Count;

        Transport->HandleBytes += (uint32_t)Count;
    }

    return TransportRead(Transport, Scratch, Bytes, Size);
}

static void
TransportFinishResponse(connection_transport* Transport)
{
    Transport->HandleBytes = 0;
    Transport->SharedHandle = 0;
}

static bool
TransportHasSharedHandle(connection_transport* Transport)
{
    return Transport->SharedHandle != 0;
}

static bool
TransportImportShared(connection_transport* Transport, shared_memchunk* Shared, uint64_t Size)
{
    HANDLE Source = (HANDLE)(uintptr_t)Transport->SharedHandle;
    Transport->SharedHandle = 0;
    HANDLE Local = nullptr;
    if (!DuplicateHandle(Transport->Server, Source, GetCurrentProcess(), &Local, FILE_MAP_READ, false, 0))
        return false;

    bool Ok = ImportSharedMemChunk(Shared, Local, Size);
    CloseHandle(Local);

    return Ok;
}

static bool
TransportWait(connection_transport* Transport, bool Writing, uint32_t TimeoutMs)
{
    HANDLE Event = Writing ? Transport->Write.Op.hEvent : Transport->Read.Op.hEvent;

    return Event && WaitForSingleObject(Event, TimeoutMs) == WAIT_OBJECT_0;
}

static intptr_t
TransportFd(connection_transport* Transport)
{
    return (intptr_t)(Transport->Write.Pending ? Transport->Write.Op.hEvent : Transport->Read.Op.hEvent);
}

static bool
TransportWriteReady(connection_transport* Transport)
{
    return !Transport->Write.Pending;
}
