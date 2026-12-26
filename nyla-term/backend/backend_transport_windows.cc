static void
InitBackendListenerTransport(backend_listener_transport* Listener)
{
    *Listener = backend_listener_transport{};
    Listener->Fd = -1;
}

static bool
BackendNextPipe(backend_listener_transport* Listener, bool First)
{
    private_security* Security = PrivateSecurity();
    if (!Security)
        return false;

    HANDLE Pipe = CreateNamedPipeW(Listener->Path, PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED |
                                    (First ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0),
                                    PIPE_TYPE_BYTE | PIPE_REJECT_REMOTE_CLIENTS, PIPE_UNLIMITED_INSTANCES,
                                    65536, 65536, 0, &Security->Attributes);
    if (Pipe == INVALID_HANDLE_VALUE)
        return false;

    if (!AttachBackendPipe(Listener->Work.Iocp, Pipe)) {
        CloseHandle(Pipe);

        return false;
    }

    Listener->Fd = (intptr_t)Pipe;
    Listener->Connect = backend_io{};
    Listener->Connect.Work = &Listener->Work;
    bool Connected = ConnectNamedPipe(Pipe, &Listener->Connect.Op) != 0;
    DWORD Error = Connected ? ERROR_SUCCESS : GetLastError();
    if (Connected || Error == ERROR_IO_PENDING) {
        Listener->Connect.Pending = true;

        return true;
    }

    if (Error == ERROR_PIPE_CONNECTED) {
        Listener->Connect.Ready = true;
        QueueBackendWork(&Listener->Work);

        return true;
    }

    CloseHandle(Pipe);
    Listener->Fd = -1;

    return false;
}

static bool
BackendListen(backend_listener_transport* Listener, const char* Path)
{
    char Prefix[128];
    if (!PipePrefix(Prefix, sizeof(Prefix)) || strncmp(Path, Prefix, strlen(Prefix)) ||
        Path[strlen(Prefix)] != '-' || !WidePath(Path, Listener->Path, COUNT(Listener->Path)))
        return false;

    Listener->Bound = BackendNextPipe(Listener, true);

    return Listener->Bound;
}

static intptr_t
BackendAccept(backend_listener_transport* Listener)
{
    if (Listener->Fd < 0 || !Listener->Connect.Ready)
        return -1;

    intptr_t Fd = Listener->Fd;
    DWORD Error = Listener->Connect.Error;
    Listener->Fd = -1;
    bool Listening = BackendNextPipe(Listener, false);
    if (Error || !Listening) {
        CloseHandle((HANDLE)Fd);

        return -1;
    }

    return Fd;
}

static void
BackendDisconnect(backend_channel* Channel)
{
    if (Channel->Fd >= 0) {
        CloseBackendIo(&Channel->Work, (HANDLE)Channel->Fd, &Channel->Read.Io);
        CloseBackendIo(&Channel->Work, (HANDLE)Channel->Fd, &Channel->Write.Io);
        CloseHandle((HANDLE)Channel->Fd);
    }

    RemoveBackendWork(&Channel->Work);
    Channel->Fd = -1;
}

static void
BackendCloseFd(intptr_t Fd)
{
    if (Fd >= 0)
        CloseHandle((HANDLE)Fd);
}

static intptr_t
BackendConnectionFd(backend_channel* Channel)
{
    return Channel->Fd;
}

static int32_t
BackendRead(backend_channel* Channel, uint8_t* Bytes, uint32_t Size)
{
    return BackendPipeTransfer((HANDLE)Channel->Fd, &Channel->Work, &Channel->Read, Bytes, Size, false);
}

static int32_t
BackendWrite(backend_channel* Channel, uint8_t* Bytes, uint32_t Size, shared_memchunk* Shared)
{
    while (Channel->WireSent < sizeof(Channel->WireHandle)) {
        int32_t Count = BackendPipeTransfer((HANDLE)Channel->Fd, &Channel->Work, &Channel->Write,
                                             (uint8_t*)&Channel->WireHandle + Channel->WireSent,
                                             (uint32_t)sizeof(Channel->WireHandle) - Channel->WireSent, true);
        if (Count <= 0)
            return Count;

        Channel->WireSent += (uint32_t)Count;
    }

    return BackendPipeTransfer((HANDLE)Channel->Fd, &Channel->Work, &Channel->Write, Bytes, Size, true);
}

static void
InitBackendChannel(backend_channel* Channel)
{
    request* Request = Channel->Request;
    backend_work Work = Channel->Work;
    memset(Channel, 0, sizeof(*Channel));
    Channel->Request = Request;
    Channel->Fd      = -1;
    Channel->Work    = Work;
}

static void
InitBackendTransport(backend_transport* Transport)
{
    memset(Transport, 0, sizeof(*Transport));
    InitBackendListenerTransport(&Transport->Listener);
    Transport->Listener.Work.Iocp = &Transport->Iocp;
    Transport->Listener.Work.Kind = BackendWorkAccept;

    for (uint32_t i = 0; i < COUNT(Transport->Channels); ++i) {
        InitBackendChannel(Transport->Channels + i);
        Transport->Channels[i].Work.Iocp  = &Transport->Iocp;
        Transport->Channels[i].Work.Kind  = BackendWorkChannel;
        Transport->Channels[i].Work.Index = i;
    }
}

static void
SubmitBackendReply(backend_channel* Channel, term_command_buffer* Cmd)
{
    DASSERT(!Channel->ReplyPending && !Channel->Received);

    Channel->Reply        = Cmd;
    Channel->Sent         = 0;
    Channel->ReplyPending = true;
    Channel->WireSent     = 0;
    Channel->WireHandle   = Cmd->Shared ? (uint64_t)(uintptr_t)Cmd->Shared->ReadHandle : 0;
}
