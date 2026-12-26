static void
InitPty(pty* Pty)
{
    *Pty = pty{};
    Pty->Fd = Pty->Pid = -1;
}

static void
PtyClose(pty* Pty)
{
    if (Pty->Fd >= 0) {
        close(Pty->Fd);
        Pty->Fd = -1;
    }

    if (Pty->Pid > 0) {
        kill(Pty->Pid, SIGHUP);
        int Status;
        for (uint32_t i = 0; i < 100; ++i) {
            pid_t Result = waitpid(Pty->Pid, &Status, WNOHANG);
            if (Result == Pty->Pid || (Result < 0 && errno == ECHILD)) {
                Pty->Pid = -1;
                break;
            }

            SleepMicros(1000);
        }

        if (Pty->Pid > 0) {
            kill(Pty->Pid, SIGKILL);
            while (waitpid(Pty->Pid, &Status, 0) < 0 && errno == EINTR) {
            }

            Pty->Pid = -1;
        }
    }
}

static bool
PtyOpen(pty* Pty, alloc* Scratch, uint32_t Cols, uint32_t Rows, const char* Command)
{
    DASSERT(Pty->Pending);
    winsize Size{};
    Size.ws_col = (uint16_t)Cols;
    Size.ws_row = (uint16_t)Rows;

    passwd* User = getpwuid(getuid());
    const char* Shell = User && User->pw_shell[0] ? User->pw_shell : "/bin/sh";

    uint8_t* Mark = Scratch->At;
    char** ChildEnv = PUSH_ALLOC_UNINITIALIZED(Scratch, char*, 4096);
    extern char** environ;
    uint32_t EnvCount = 0;

    for (char** At = environ; *At; ++At) {
        if (!strncmp(*At, "TERM=", 5) || !strncmp(*At, "COLORTERM=", 10))
            continue;

        if (EnvCount + 3 >= 4096) {
            Scratch->At = Mark;
            return false;
        }

        ChildEnv[EnvCount++] = *At;
    }

    ChildEnv[EnvCount++] = (char*)"TERM=xterm-256color";
    ChildEnv[EnvCount++] = (char*)"COLORTERM=truecolor";
    ChildEnv[EnvCount] = nullptr;

    char* Args[] = {(char*)Shell, (char*)(Command ? "-c" : "-l"), (char*)Command, nullptr};
    pid_t Pid = forkpty(&Pty->Fd, nullptr, nullptr, &Size);
    if (Pid < 0) {
        Scratch->At = Mark;
        return false;
    }

    if (!Pid) {
        signal(SIGPIPE, SIG_DFL);

        if (!Command && (!User || chdir(User->pw_dir) < 0))
            _exit(126);

        execve(Shell, Args, ChildEnv);
        _exit(127);
    }

    Scratch->At = Mark;

    Pty->Pid = Pid;
    Pty->Eof = false;
    Pty->Begin = Pty->End = 0;

    int Flags = fcntl(Pty->Fd, F_GETFL);
    if (Flags < 0 || fcntl(Pty->Fd, F_SETFL, Flags | O_NONBLOCK) < 0 || fcntl(Pty->Fd, F_SETFD, FD_CLOEXEC) < 0) {
        PtyClose(Pty);
        return false;
    }

    return true;
}

static void
PtyResize(pty* Pty, uint32_t Cols, uint32_t Rows)
{
    winsize Size{};
    Size.ws_col = (uint16_t)Cols;
    Size.ws_row = (uint16_t)Rows;

    while (ioctl(Pty->Fd, TIOCSWINSZ, &Size) < 0 && errno == EINTR) {
    }
}

static uint32_t
PtyRead(pty* Pty, uint8_t* Buffer, uint32_t Capacity)
{
    ssize_t Count;
    do {
        Count = read(Pty->Fd, Buffer, Capacity);
    } while (Count < 0 && errno == EINTR);
    if (!Count || (Count < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
        Pty->Eof = true;
        close(Pty->Fd);
        Pty->Fd = -1;
    }

    return Count > 0 ? (uint32_t)Count : 0;
}

static uint32_t
PtyWrite(pty* Pty, byteview Bytes)
{
    ssize_t Written;
    do {
        Written = write(Pty->Fd, Bytes.Data, Bytes.Size);
    } while (Written < 0 && errno == EINTR);

    return Written > 0 ? (uint32_t)Written : 0;
}

static void
PtyReap(pty* Pty)
{
    if (Pty->Pid > 0 && waitpid(Pty->Pid, nullptr, WNOHANG) == Pty->Pid)
        Pty->Pid = -1;
}

static void
PtyDefaultName(char* Name, uint32_t Capacity)
{
    passwd* User = getpwuid(getuid());
    const char* Shell = User && User->pw_shell[0] ? User->pw_shell : "/bin/sh";
    const char* Base = strrchr(Shell, '/');
    snprintf(Name, Capacity, "%s", Base ? Base + 1 : Shell);
}

static uint32_t
PtyForegroundPid(pty* Pty)
{
    pid_t Group = tcgetpgrp(Pty->Fd);

    return Group > 0 ? (uint32_t)Group : 0;
}

static bool
PtyCommandName(char* Command, char* Name, uint32_t Capacity)
{
    Command[strcspn(Command, " :")] = 0;

    char* Base = strrchr(Command, '/');
    Base = Base ? Base + 1 : Command;
    if (*Base == '-')
        ++Base;

    snprintf(Name, Capacity, "%s", Base);

    return Name[0] != 0;
}

static void
PtyBindWork(pty* Pty, backend_transport* Transport, uint32_t Index)
{
}
