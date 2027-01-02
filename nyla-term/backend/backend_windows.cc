static uint32_t Interrupted;

static BOOL WINAPI
Interrupt(DWORD Event)
{
    AtomicStore32(&Interrupted, 1);

    return true;
}

static void
ProgressBackendChannel(backend* Backend, uint32_t Index, uint64_t Now)
{
    backend_channel* Channel = Backend->Transport.Channels + Index;
    if (Channel->Fd < 0 || ExpireConnection(Backend, Index, Now))
        return;

    backend_connection* Peer = Backend->Peers + Index;
    if (!Channel->ReplyPending && !Channel->Received) {
        response Response{};
        if (NotifySnapshot(Backend, Peer, Now, &Response)) {
            BeginConnectionReply(Backend, Index, &Response, 0);
        } else if (Response.Status == StatusFailed) {
            DisconnectBackendChannel(Channel);
            ReleaseConnection(Backend, Peer);
            return;
        }
    }

    backend_io_result Result = BackendIoPending;
    if (!Channel->ReplyPending) {
        Result = ReadBackendRequest(Channel);
        if (Result == BackendIoComplete) {
            response Response{};
            Dispatch(Backend, Peer, Channel->Request, &Response);
            BeginConnectionReply(Backend, Index, &Response, Peer->CopySize);
        }
    }

    if (Result != BackendIoDisconnected && Channel->ReplyPending) {
        Result = WriteBackendReply(Channel);
        if (Result == BackendIoComplete)
            CompleteConnectionReply(Backend, Index);

        if (Result != BackendIoDisconnected && !Channel->Write.Io.Pending)
            QueueBackendWork(&Channel->Work);
    }

    if (Result == BackendIoDisconnected) {
        DisconnectBackendChannel(Channel);
        ReleaseConnection(Backend, Peer);
    }
}

static bool
ProgressBackendWork(backend* Backend, backend_work* Work, uint64_t Deadline)
{
    switch (Work->Kind) {
    case BackendWorkAccept: {
        uint32_t Slot = AcceptConnection(Backend);
        if (Backend->Transport.Listener.Fd < 0)
            return false;

        if (Slot)
            QueueBackendWork(&Backend->Transport.Channels[Slot - 1].Work);
    } break;

    case BackendWorkChannel: {
        ProgressBackendChannel(Backend, Work->Index, GetMonoTimeMicros());
    } break;

    case BackendWorkPty: {
        backend_session* Session = Backend->Sessions[Work->Index];
        if (!Session || !Session->Id || Session->Pty.Eof)
            break;

        PtyFlush(&Session->Pty);
        if (ReadPty(Backend, Session, MinU64(Deadline, GetMonoTimeMicros() + 250)))
            QueueBackendWork(Work);
    } break;
    }

    return true;
}

static void
QueueDueSnapshots(backend* Backend, uint64_t Now)
{
    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        backend_channel* Channel = Backend->Transport.Channels + i;
        if (Channel->Fd < 0 || ExpireConnection(Backend, i, Now))
            continue;

        if (!Channel->ReplyPending && !Channel->Received && SnapshotDeadline(Backend, Backend->Peers + i) <= Now)
            QueueBackendWork(&Channel->Work);
    }
}

static uint64_t
BackendWindowsDeadline(backend* Backend)
{
    uint64_t Deadline = Backend->NamesAt;
    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        backend_channel* Channel = Backend->Transport.Channels + i;
        if (Channel->Fd < 0)
            continue;

        backend_connection* Peer = Backend->Peers + i;
        Deadline = MinU64(Deadline, BackendConnectionDeadline(Peer));
        if (!Channel->ReplyPending && !Channel->Received)
            Deadline = MinU64(Deadline, SnapshotDeadline(Backend, Peer));
    }

    return Deadline;
}

static bool
Serve(backend* Backend, const char* Path, const char* Command, bool Empty, HANDLE StartupLock)
{
    backend_iocp* Iocp = &Backend->Transport.Iocp;
    Iocp->Port = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1);
    if (!Iocp->Port || !BackendListen(&Backend->Transport.Listener, Path))
        return false;

    if (StartupLock && StartupLock != INVALID_HANDLE_VALUE)
        CloseHandle(StartupLock);

    InitPalette(Backend->Palette);
    if (!UserDirectory(Backend->SettingsDirectory, sizeof(Backend->SettingsDirectory)))
        Backend->SettingsDirectory[0] = 0;

    Backend->Theme = UINT32_MAX;
    BackendLoadTheme(Backend);
    if (!Empty && !NewSession(Backend, 80, 24, Command))
        return false;

    SetConsoleCtrlHandler(Interrupt, true);
    LOG("[nyla-term] listening on %s", Path);
    uint64_t ShutdownAt = 0;

    while (!Backend->Stop && !AtomicLoad32(&Interrupted)) {
        RewindAlloc(&Backend->Scratch);
        uint64_t Now = GetMonoTimeMicros();
        if (Now >= Backend->NamesAt) {
            SessionNames(Backend);
            Backend->NamesAt = Now + 500000;
        }

        QueueDueSnapshots(Backend, Now);
        for (uint32_t i = 0; i < 64; ++i) {
            backend_completion_result Result = WaitBackendCompletion(Iocp, 0);
            if (Result == BackendCompletionFailed)
                return false;

            if (Result == BackendCompletionTimeout)
                break;
        }

        uint64_t WorkDeadline = GetMonoTimeMicros() + 1000;
        while (Iocp->First && !Backend->Stop && GetMonoTimeMicros() < WorkDeadline) {
            backend_work* Work = TakeBackendWork(Iocp);
            if (!ProgressBackendWork(Backend, Work, WorkDeadline))
                return false;
        }

        if (Backend->Stop)
            break;

        Now = GetMonoTimeMicros();
        uint64_t Deadline = BackendWindowsDeadline(Backend);
        bool HasConnections = false;
        bool LiveSessions = false;
        for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i)
            HasConnections |= Backend->Transport.Channels[i].Fd >= 0;

        for (uint32_t i = 0; i < MAX_SESSIONS; ++i) {
            backend_session* Session = Backend->Sessions[i];
            LiveSessions |= Session && Session->Id && !Session->Pty.Eof;
        }

        if (HasConnections || LiveSessions) {
            ShutdownAt = 0;
        } else if (!ShutdownAt) {
            ShutdownAt = Now + 1000000;
        } else if (Now >= ShutdownAt) {
            break;
        }

        if (ShutdownAt)
            Deadline = MinU64(Deadline, ShutdownAt);

        uint64_t Current = GetMonoTimeMicros();
        DWORD Timeout = Iocp->First ? 0 : (DWORD)MinU64((Deadline - MinU64(Deadline, Current) + 999) / 1000, (uint64_t)500);
        if (WaitBackendCompletion(Iocp, Timeout) == BackendCompletionFailed)
            return false;
    }

    return true;
}

static void
UserInit1()
{
}

static void
UserMain()
{
    std_args Args = ParseStdArgs();
    if (Args.Count < 2 || Args.Count > 5 || Args.Count == 4 ||
        (Args.Count == 5 && strcmp(Args.Values[3], "--startup-lock"))) {
        fprintf(stderr, "usage: nyla-term-backend PIPE [SHELL_COMMAND | --empty]\n");

        exit(2);
    }

    HANDLE Lock = nullptr;
    if (Args.Count == 5) {
        char* End = nullptr;
        unsigned long long Value = strtoull(Args.Values[4], &End, 10);
        DWORD Flags = 0;
        Lock = (HANDLE)(uintptr_t)Value;
        if (!Args.Values[4][0] || *End || !Lock || Lock == INVALID_HANDLE_VALUE ||
            !GetHandleInformation(Lock, &Flags) || !SetHandleInformation(Lock, HANDLE_FLAG_INHERIT, 0))
            exit(2);
    }

    backend* Backend = PUSH_ALLOC(&PermanentAlloc, backend, 1);
    InitBackend(Backend);
    Backend->Scratch = AllocAlloc(MEMCHUNK_SIZE);
    bool Empty = Args.Count >= 3 && !strcmp(Args.Values[2], "--empty");
    bool Ok = Serve(Backend, Args.Values[1], Args.Count >= 3 && !Empty ? Args.Values[2] : nullptr, Empty, Lock);
    if (!Ok)
        fprintf(stderr, "nyla-term-backend: Windows error %lu\n", GetLastError());

    exit(Ok ? 0 : 1);
}
