enum backend_work_kind
{
    BackendWorkAccept,
    BackendWorkChannel,
    BackendWorkPty,
};

struct backend_iocp
{
    struct work
    {
        backend_iocp*     Iocp;
        work*             Next;
        backend_work_kind Kind;
        uint32_t          Index;
        bool              Queued;
    };

    HANDLE Port;
    work*  First;
    work*  Last;
};

using backend_work = backend_iocp::work;

struct backend_io
{
    OVERLAPPED    Op;
    backend_work* Work;
    DWORD         Count;
    DWORD         Error;
    bool          Pending;
    bool          Ready;
};

struct backend_pipe_io
{
    backend_io Io;
    uint8_t    Bytes[4096];
};

enum backend_completion_result
{
    BackendCompletionFailed,
    BackendCompletionTimeout,
    BackendCompletionReady,
};

static void
QueueBackendWork(backend_work* Work)
{
    if (Work->Queued)
        return;

    backend_iocp* Iocp = Work->Iocp;
    Work->Queued = true;
    Work->Next = nullptr;
    if (Iocp->Last)
        Iocp->Last->Next = Work;
    else
        Iocp->First = Work;

    Iocp->Last = Work;
}

static backend_work*
TakeBackendWork(backend_iocp* Iocp)
{
    backend_work* Work = Iocp->First;
    if (!Work)
        return nullptr;

    Iocp->First = Work->Next;
    if (!Iocp->First)
        Iocp->Last = nullptr;

    Work->Next = nullptr;
    Work->Queued = false;

    return Work;
}

static void
RemoveBackendWork(backend_work* Work)
{
    if (!Work->Queued)
        return;

    backend_iocp* Iocp = Work->Iocp;
    backend_work* Previous = nullptr;
    for (backend_work* At = Iocp->First; At; At = At->Next) {
        if (At != Work) {
            Previous = At;
            continue;
        }

        if (Previous)
            Previous->Next = Work->Next;
        else
            Iocp->First = Work->Next;

        if (Iocp->Last == Work)
            Iocp->Last = Previous;

        Work->Next = nullptr;
        Work->Queued = false;
        return;
    }

    DASSERT(false);
}

static bool
AttachBackendPipe(backend_iocp* Iocp, HANDLE Pipe)
{
    return CreateIoCompletionPort(Pipe, Iocp->Port, 0, 0) == Iocp->Port;
}

static backend_completion_result
WaitBackendCompletion(backend_iocp* Iocp, DWORD Timeout)
{
    DWORD Count = 0;
    ULONG_PTR Key = 0;
    OVERLAPPED* Op = nullptr;
    bool Ok = GetQueuedCompletionStatus(Iocp->Port, &Count, &Key, &Op, Timeout) != 0;
    DWORD Error = Ok ? ERROR_SUCCESS : GetLastError();
    if (!Op && !Ok)
        return Error == WAIT_TIMEOUT ? BackendCompletionTimeout : BackendCompletionFailed;

    backend_work* Work = (backend_work*)Key;
    if (Op) {
        backend_io* Io = (backend_io*)Op;
        DASSERT(Io->Pending && !Io->Ready);
        Io->Pending = false;
        Io->Ready = true;
        Io->Count = Count;
        Io->Error = Error;
        Work = Io->Work;
    }

    if (Work)
        QueueBackendWork(Work);

    return BackendCompletionReady;
}

static int32_t
BackendPipeTransfer(HANDLE Pipe, backend_work* Work, backend_pipe_io* Transfer,
                    uint8_t* Bytes, uint32_t Size, bool Writing)
{
    backend_io* Io = &Transfer->Io;
    if (Io->Pending)
        return 0;

    if (Io->Ready) {
        Io->Ready = false;
        if (Io->Error || !Io->Count || Io->Count > Size)
            return -1;

        if (!Writing)
            memcpy(Bytes, Transfer->Bytes, Io->Count);

        return (int32_t)Io->Count;
    }

    Io->Op = OVERLAPPED{};
    Io->Work = Work;
    uint32_t Capacity = MinU32(Size, (uint32_t)sizeof(Transfer->Bytes));
    if (Writing)
        memcpy(Transfer->Bytes, Bytes, Capacity);

    DWORD Count = 0;
    bool Ok = Writing ? WriteFile(Pipe, Transfer->Bytes, Capacity, &Count, &Io->Op) != 0 :
                        ReadFile(Pipe, Transfer->Bytes, Capacity, &Count, &Io->Op) != 0;
    if (!Ok && GetLastError() != ERROR_IO_PENDING)
        return -1;

    Io->Pending = true;

    return 0;
}

static void
CloseBackendIo(backend_work* Work, HANDLE Pipe, backend_io* Io)
{
    if (Io->Pending) {
        CancelIoEx(Pipe, &Io->Op);
        while (Io->Pending)
            ASSERT_ALWAYS(WaitBackendCompletion(Work->Iocp, INFINITE) != BackendCompletionFailed);
    }

    *Io = backend_io{};
}
