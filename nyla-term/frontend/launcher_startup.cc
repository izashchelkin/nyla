static backend_connect_result
ConnectBackend(connection* Connection, const char* Endpoint)
{
    if (Connect(Connection, Endpoint))
        return BackendConnected;

    int Error = errno;
    Disconnect(Connection);

    if (Error == EAGAIN || Error == EINTR)
        return BackendConnectPending;

    if (Error != ENOENT && Error != ECONNREFUSED)
        return BackendConnectFailed;

    intptr_t Lock = LockBackend(Endpoint, false);
    if (Lock < 0)
        return errno == EWOULDBLOCK || errno == EAGAIN || errno == EINTR ? BackendConnectPending : BackendConnectFailed;

    backend_connect_result Result = BackendConnected;

    if (!Connect(Connection, Endpoint)) {
        Error = errno;
        Disconnect(Connection);
        Result = BackendConnectFailed;

        if (Error == EAGAIN || Error == EINTR) {
            Result = BackendConnectPending;
        } else if (Error == ENOENT || (Error == ECONNREFUSED && RemoveStaleSocket(Endpoint))) {
            if (LaunchBackend(Connection->Scratch, Endpoint, nullptr, Lock))
                Result = BackendConnectPending;
        }
    }

    CloseBackendLock(Lock);

    return Result;
}

static int
StartupConnect(startup_result* Result, int ArgCount, char** Args)
{
    InitLauncher();
    InitConnection(&Result->Connection, &Result->Scratch);

    const char* ProfileName = "default";
    const char* Command = nullptr;
    const char* Socket = nullptr;
    bool Stop = false;
    bool PrintSocket = false;

    for (int i = 1; i < ArgCount; ++i) {
        if (!strcmp(Args[i], "--profile") && i + 1 < ArgCount) {
            ProfileName = Args[++i];
        } else if (!strcmp(Args[i], "--command") && i + 1 < ArgCount) {
            Command = Args[++i];
        } else if (!strcmp(Args[i], "--socket") && i + 1 < ArgCount) {
            Socket = Args[++i];
        } else if (!strcmp(Args[i], "--stop")) {
            Stop = true;
        } else if (!strcmp(Args[i], "--print-socket")) {
            PrintSocket = true;
        } else {
            bool Help = !strcmp(Args[i], "--help");
            fprintf(Help ? stdout : stderr,
                    "usage: nyla-term [--profile NAME] [--command COMMAND] [--stop]\n"
                    "       nyla-term [--profile NAME] --print-socket\n"
                    "       nyla-term --socket PATH [--command COMMAND] [--stop]\n");

            return Help ? -1 : 2;
        }
    }

    if (!ProfileNameValid(ProfileName)) {
        fprintf(stderr, "nyla-term: profile names use up to 48 letters, digits, hyphens or underscores\n");

        return 2;
    }

    if (!Result->Store)
        Result->Store = PUSH_ALLOC(&PermanentAlloc, profile_store, 1);

    if (!Result->Profile)
        Result->Profile = PUSH_ALLOC(&PermanentAlloc, backend_profile, 1);

    if (!InitProfileStore(Result->Store, Result->Profile, ProfileName, Socket)) {
        fprintf(stderr, "nyla-term: invalid backend endpoint or profile directory\n");

        return Socket ? 2 : 1;
    }

    Result->CommandMode = Command != nullptr;

    if (PrintSocket) {
        puts(Result->Profile->Endpoint);

        return -1;
    }

    if (!PrepareProfileStore(Result->Store)) {
        fprintf(stderr, "nyla-term: backend directory must be private and owned by you: %s\n", Result->Store->Directory);

        return 1;
    }

    intptr_t Lock = LockBackend(Result->Profile->Endpoint, true);
    if (Lock < 0) {
        perror("nyla-term startup lock");

        return 1;
    }

    bool Connected = Connect(&Result->Connection, Result->Profile->Endpoint);
    int ConnectError = errno;

    if (Connected) {
        term_command_buffer* Cmd = &Result->Connection.Outgoing;
        TermPushRequest(Cmd, Stop ? RequestStop : RequestSnapshot, 0);
        response Response{};

        if (!SubmitRequestAndWait(&Result->Connection, Cmd, &Response)) {
            fprintf(stderr, "nyla-term: backend request failed\n");
            Disconnect(&Result->Connection);
            CloseBackendLock(Lock);

            return 1;
        }

        if (Stop) {
            Disconnect(&Result->Connection);
            CloseBackendLock(Lock);

            return -1;
        }

        if (Command && !Result->Connection.Snapshot->SessionCount) {
            request* Request = TermPushRequest(Cmd, RequestCreateSession, 0);
            Request->Cols = 80;
            Request->Rows = 24;
            Request->Size = (uint32_t)strlen(Command);
            if (Request->Size > INPUT_CAPACITY) {
                Disconnect(&Result->Connection);
                CloseBackendLock(Lock);

                return 2;
            }

            memcpy(Request->Data, Command, Request->Size);

            if (!SubmitRequestAndWait(&Result->Connection, Cmd, &Response)) {
                Disconnect(&Result->Connection);
                CloseBackendLock(Lock);

                return 1;
            }
        }
    } else {
        Disconnect(&Result->Connection);

        if (ConnectError != ENOENT && ConnectError != ECONNREFUSED) {
            errno = ConnectError;
            perror("nyla-term connect");
            CloseBackendLock(Lock);

            return 1;
        }

        if (Stop) {
            CloseBackendLock(Lock);

            return -1;
        }

        if (ConnectError == ECONNREFUSED && !RemoveStaleSocket(Result->Profile->Endpoint)) {
            perror("nyla-term stale socket");
            CloseBackendLock(Lock);

            return 1;
        }

        bool Launched = LaunchBackend(&Result->Scratch, Result->Profile->Endpoint, Command, Lock);

        for (uint32_t i = 0; Launched && i < 500; ++i) {
            if (Connect(&Result->Connection, Result->Profile->Endpoint)) {
                Connected = true;
                break;
            }

            Disconnect(&Result->Connection);
            StartupPause();
        }
    }

    CloseBackendLock(Lock);

    if (!Connected) {
        char LogPath[512];
        if (BackendLogPath(Result->Profile->Endpoint, LogPath, sizeof(LogPath))) {
            fprintf(stderr, "nyla-term: backend startup failed; see %s\n", LogPath);
        } else {
            fprintf(stderr, "nyla-term: backend startup failed\n");
        }

        return 1;
    }

    if (!SaveProfile(Result->Store, Result->Profile, false)) {
        fprintf(stderr, "nyla-term: unable to save backend profile\n");
        Disconnect(&Result->Connection);

        return 1;
    }

    return 0;
}

static int
Startup(startup_result* Result, int ArgCount, char** Args)
{
    if (!Result->Scratch.Begin)
        Result->Scratch = AllocAlloc(MEMCHUNK_SIZE);

    uint8_t* Mark = Result->Scratch.At;
    int Status = StartupConnect(Result, ArgCount, Args);
    Result->Scratch.At = Mark;

    return Status;
}
