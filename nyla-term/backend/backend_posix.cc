static volatile sig_atomic_t Interrupted;
static uint32_t FirstSession;

static bool
InitShellLocale()
{
    char* Locale = getenv("LC_ALL");
    if (!Locale || !Locale[0])
        Locale = getenv("LC_CTYPE");

    if (!Locale || !Locale[0])
        Locale = getenv("LANG");

    if (Locale && Locale[0])
        return true;

    return setenv("LC_CTYPE", SHELL_UTF8_LOCALE, 1) == 0;
}

static void
Interrupt(int Signal)
{
    if (Signal != SIGCHLD)
        Interrupted = 1;
}

static bool
Serve(backend* Backend, const char* Path, const char* Command, bool Empty, int* StartupLock)
{
    if (!BackendListen(&Backend->Transport.Listener, Path))
        return false;

    if (*StartupLock >= 0) {
        close(*StartupLock);
        *StartupLock = -1;
    }

    InitPalette(Backend->Palette);
    if (!SettingsDirectory(Path, Backend->SettingsDirectory, sizeof(Backend->SettingsDirectory)))
        Backend->SettingsDirectory[0] = 0;

    Backend->Theme = UINT32_MAX;
    BackendLoadTheme(Backend);
    signal(SIGPIPE, SIG_IGN);

    if (!Empty && !NewSession(Backend, 80, 24, Command))
        return false;

    struct sigaction Action{};
    Action.sa_handler = Interrupt;
    sigemptyset(&Action.sa_mask);
    sigaction(SIGTERM, &Action, nullptr);
    sigaction(SIGINT, &Action, nullptr);
    sigaction(SIGCHLD, &Action, nullptr);
    LOG("[nyla-term] listening on %s", Path);

    uint64_t ShutdownAt = 0;

    while (!Backend->Stop && !Interrupted) {
        RewindAlloc(&Backend->Scratch);

        uint64_t Now = GetMonoTimeMicros();
        if (Now >= Backend->NamesAt) {
            SessionNames(Backend);
            Backend->NamesAt = Now + 500000;
        }

        pollfd* Poll = PUSH_ALLOC_UNINITIALIZED(&Backend->Scratch, pollfd, 1 + MAX_CONNECTIONS + MAX_SESSIONS);
        pollfd** PeerPoll = PUSH_ALLOC(&Backend->Scratch, pollfd*, MAX_CONNECTIONS);
        pollfd** SessionPoll = PUSH_ALLOC(&Backend->Scratch, pollfd*, MAX_SESSIONS);
        uint32_t PollCount = 1;
        Poll[0] = pollfd{BackendListenerFd(&Backend->Transport.Listener), POLLIN, 0};

        bool HasConnections = false;
        uint64_t SnapshotAt = UINT64_MAX;
        uint64_t ConnectionAt = UINT64_MAX;

        for (uint32_t i = 0; i < COUNT(Backend->Peers); ++i) {
            backend_channel* Channel = Backend->Transport.Channels + i;
            int Fd = BackendConnectionFd(Channel);
            if (Fd < 0)
                continue;

            backend_connection* Peer = Backend->Peers + i;
            if (ExpireConnection(Backend, i, GetMonoTimeMicros()))
                continue;

            ConnectionAt = MinU64(ConnectionAt, BackendConnectionDeadline(Peer));

            if (!Channel->ReplyPending && !Channel->Received) {
                response Response{};
                if (NotifySnapshot(Backend, Peer, GetMonoTimeMicros(), &Response)) {
                    BeginConnectionReply(Backend, i, &Response, 0);
                } else if (Response.Status == StatusFailed) {
                    DisconnectBackendChannel(Channel);
                    ReleaseConnection(Backend, Peer);
                    continue;
                } else {
                    SnapshotAt = MinU64(SnapshotAt, SnapshotDeadline(Backend, Peer));
                }
            }

            PeerPoll[i] = Poll + PollCount++;
            *PeerPoll[i] = pollfd{Fd, (short)(Channel->ReplyPending ? POLLOUT : POLLIN), 0};
            HasConnections = true;
        }

        bool LiveSessions = false;

        for (uint32_t i = 0; i < COUNT(Backend->Sessions); ++i) {
            backend_session* Session = Backend->Sessions[i];
            if (!Session || !Session->Id)
                continue;

            LiveSessions |= !Session->Pty.Eof;
            PtyFlush(&Session->Pty);

            PtyReap(&Session->Pty);

            bool Pending = Session->Pty.Begin < Session->Pty.End;
            bool CanRead = PTY_QUEUE_CAPACITY - (Session->Pty.End - Session->Pty.Begin) >= REPLY_CAPACITY;

            if (Session->Pty.Fd >= 0) {
                SessionPoll[i] = Poll + PollCount++;
                *SessionPoll[i] = pollfd{Session->Pty.Fd, (short)((CanRead ? POLLIN : 0) | (Pending ? POLLOUT : 0)), 0};
            }
        }

        if (HasConnections || LiveSessions)
            ShutdownAt = 0;
        else if (!ShutdownAt)
            ShutdownAt = Now + 1000000;
        else if (Now >= ShutdownAt)
            break;

        int Timeout = (int)MinU64((uint64_t)500, (Backend->NamesAt - MinU64(Backend->NamesAt, GetMonoTimeMicros()) + 999) / 1000);

        if (!LiveSessions)
            Timeout = -1;

        if (SnapshotAt != UINT64_MAX) {
            int Remaining = (int)((SnapshotAt - MinU64(SnapshotAt, GetMonoTimeMicros()) + 999) / 1000);
            Timeout = Timeout < 0 ? Remaining : MinI32(Timeout, Remaining);
        }

        if (ConnectionAt != UINT64_MAX) {
            int Remaining = (int)((ConnectionAt - MinU64(ConnectionAt, GetMonoTimeMicros()) + 999) / 1000);
            Timeout = Timeout < 0 ? Remaining : MinI32(Timeout, Remaining);
        }

        if (ShutdownAt) {
            int Remaining = (int)((ShutdownAt - MinU64(ShutdownAt, GetMonoTimeMicros()) + 999) / 1000);
            Timeout = Timeout < 0 ? Remaining : MinI32(Timeout, Remaining);
        }

        int Ready = poll(Poll, PollCount, Timeout);
        if (Ready < 0) {
            if (errno == EINTR)
                continue;

            return false;
        }

        uint64_t ReadDeadline = GetMonoTimeMicros() + 1000;
        bool More = true;
        while (More && GetMonoTimeMicros() < ReadDeadline) {
            More = false;
            for (uint32_t Step = 0; Step < MAX_SESSIONS && GetMonoTimeMicros() < ReadDeadline; ++Step) {
                uint32_t i = FirstSession++ % MAX_SESSIONS;
                backend_session* Session = Backend->Sessions[i];
                pollfd* Events = SessionPoll[i];
                if (!Session || !Session->Id || !Events)
                    continue;

                if (Events->revents & POLLOUT) {
                    PtyFlush(&Session->Pty);
                    Events->revents &= ~POLLOUT;
                }

                if (Events->revents & (POLLIN | POLLHUP | POLLERR)) {
                    if (ReadPty(Backend, Session, MinU64(ReadDeadline, GetMonoTimeMicros() + 250)))
                        More = true;
                    else
                        Events->revents &= ~(POLLIN | POLLHUP | POLLERR);
                }
            }
        }

        for (uint32_t i = 0; i < COUNT(Backend->Peers); ++i) {
            backend_connection* Peer = Backend->Peers + i;
            short Events = PeerPoll[i] ? PeerPoll[i]->revents : 0;
            if (!Events)
                continue;

            backend_channel* Channel = Backend->Transport.Channels + i;
            backend_io_result Result = BackendIoPending;

            if (!Channel->ReplyPending && (Events & POLLIN)) {
                Result = ReadBackendRequest(Channel);
                if (Result == BackendIoComplete) {
                    response Response{};
                    Dispatch(Backend, Peer, Channel->Request, &Response);

                    BeginConnectionReply(Backend, i, &Response, Peer->CopySize);
                }
            }

            if (Result != BackendIoDisconnected && Channel->ReplyPending) {
                Result = WriteBackendReply(Channel);
                if (Result == BackendIoComplete)
                    CompleteConnectionReply(Backend, i);
            }

            if (Result == BackendIoDisconnected || (Events & (POLLHUP | POLLERR | POLLNVAL))) {
                DisconnectBackendChannel(Channel);
                ReleaseConnection(Backend, Peer);
            }
        }

        if (Poll[0].revents & POLLIN)
            AcceptConnection(Backend);
    }

    return true;
}

static void
UserInit()
{
}

static void
UserMain()
{
    std_args Arguments = ParseStdArgs();
    int ArgCount = Arguments.Count;
    char** Args = Arguments.Values;

    if (ArgCount < 2) {
        fprintf(stderr, "usage: nyla-term-backend SOCKET [SHELL_COMMAND | --empty]\n");

        exit(2);
    }

    if (ArgCount > 5) {
        fprintf(stderr, "usage: nyla-term-backend SOCKET [SHELL_COMMAND | --empty]\n");

        exit(2);
    }

    if (ArgCount == 4) {
        fprintf(stderr, "usage: nyla-term-backend SOCKET [SHELL_COMMAND | --empty]\n");

        exit(2);
    }

    if (ArgCount == 5 && strcmp(Args[3], "--startup-lock")) {
        fprintf(stderr, "usage: nyla-term-backend SOCKET [SHELL_COMMAND | --empty]\n");

        exit(2);
    }

    if (!InitShellLocale()) {
        perror("nyla-term shell locale");

        exit(1);
    }

    int StartupLock = -1;

    if (ArgCount == 5) {
        char* End = nullptr;
        long Fd = strtol(Args[4], &End, 10);

        if (!Args[4][0] || *End)
            exit(2);

        if (Fd < 3 || Fd > INT32_MAX)
            exit(2);

        if (fcntl((int)Fd, F_GETFD) < 0)
            exit(2);

        StartupLock = (int)Fd;
        if (fcntl(StartupLock, F_SETFD, FD_CLOEXEC) < 0)
            exit(1);
    }

    backend* Backend = PUSH_ALLOC(&PermanentAlloc, backend, 1);
    InitBackend(Backend);
    Backend->Scratch = AllocAlloc(MEMCHUNK_SIZE);

    bool Empty = ArgCount >= 3 && !strcmp(Args[2], "--empty");
    bool Ok = Serve(Backend, Args[1], ArgCount >= 3 && !Empty ? Args[2] : nullptr, Empty, &StartupLock);
    if (!Ok)
        perror("nyla-term-backend");

    for (uint32_t i = 0; i < COUNT(Backend->Sessions); ++i) {
        if (Backend->Sessions[i] && Backend->Sessions[i]->Id)
            PtyClose(&Backend->Sessions[i]->Pty);
    }

    BackendRemoveEndpoint(&Backend->Transport.Listener, Args[1]);

    exit(Ok ? 0 : 1);
}
