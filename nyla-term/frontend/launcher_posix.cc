static void
InitLauncher()
{
    signal(SIGPIPE, SIG_IGN);
    signal(SIGCHLD, SIG_IGN);
}

static int
LockBackend(const char* Path, bool Wait)
{
    char LockPath[256];
    snprintf(LockPath, sizeof(LockPath), "%s.lock", Path);

    int Lock = open(LockPath, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (Lock < 0)
        return -1;

    if (flock(Lock, LOCK_EX | (Wait ? 0 : LOCK_NB)) < 0) {
        int Error = errno;
        close(Lock);
        errno = Error;

        return -1;
    }

    return Lock;
}

static void
StartupPause()
{
    timespec Delay{0, 10000000};
    nanosleep(&Delay, nullptr);
}

static bool
StartBackend(alloc* Scratch, const char* Path, const char* Command, int Lock)
{
    char* Executable = PUSH_ALLOC_UNINITIALIZED(Scratch, char, 4096);
    bool Found = LauncherExecutablePath(Executable, 4096);
    char* Resolved = PUSH_ALLOC_UNINITIALIZED(Scratch, char, 4096);

    if (!Found) {
        perror("nyla-term executable path");

        return false;
    }

    if (!realpath(Executable, Resolved)) {
        perror("nyla-term executable path");

        return false;
    }

    if (!strrchr(Resolved, '/')) {
        perror("nyla-term executable path");

        return false;
    }

    char* Base = strrchr(Resolved, '/') + 1;
    if ((size_t)(Base - Resolved) + sizeof("nyla-term-backend") > 4096) {
        return false;
    }

    memcpy(Base, "nyla-term-backend", sizeof("nyla-term-backend"));

    char LogPath[256];
    snprintf(LogPath, sizeof(LogPath), "%s.log", Path);

    int Log = open(LogPath, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (Log < 0) {
        perror("nyla-term backend log");

        return false;
    }

    char LockArgument[32];
    snprintf(LockArgument, sizeof(LockArgument), "%d", Lock);

    pid_t Pid = fork();
    if (Pid == 0) {
        signal(SIGPIPE, SIG_DFL);
        signal(SIGCHLD, SIG_DFL);

        if (setsid() < 0)
            _exit(126);

        if (fcntl(Lock, F_SETFD, 0) < 0)
            _exit(126);

        int Null = open("/dev/null", O_RDONLY);
        if (Null < 0)
            _exit(126);

        if (dup2(Null, STDIN_FILENO) < 0)
            _exit(126);

        if (dup2(Log, STDOUT_FILENO) < 0)
            _exit(126);

        if (dup2(Log, STDERR_FILENO) < 0)
            _exit(126);

        if (Null > STDERR_FILENO)
            close(Null);

        if (Log > STDERR_FILENO)
            close(Log);

        execl(Resolved, Resolved, Path, Command ? Command : "--empty", "--startup-lock", LockArgument, (char*)nullptr);
        perror("nyla-term start backend");
        _exit(127);
    }

    close(Log);

    return Pid > 0;
}

static bool
LaunchBackend(alloc* Scratch, const char* Path, const char* Command, int Lock)
{
    uint8_t* Mark = Scratch->At;
    bool Started = StartBackend(Scratch, Path, Command, Lock);
    Scratch->At = Mark;

    return Started;
}

static bool
RemoveStaleSocket(const char* Endpoint)
{
    struct stat Info{};

    if (lstat(Endpoint, &Info) < 0)
        return errno == ENOENT;

    if (!S_ISSOCK(Info.st_mode)) {
        errno = EACCES;

        return false;
    }

    if (Info.st_uid != getuid()) {
        errno = EACCES;

        return false;
    }

    return unlink(Endpoint) == 0 || errno == ENOENT;
}

static void
CloseBackendLock(intptr_t Lock)
{
    close((int)Lock);
}

static bool
BackendLogPath(const char* Endpoint, char* Path, uint32_t Capacity)
{
    int Size = snprintf(Path, Capacity, "%s.log", Endpoint);

    return Size > 0 && (uint32_t)Size < Capacity;
}
