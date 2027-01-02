static bool
PtyForegroundName(pty* Pty, alloc* Scratch, uint32_t Pid, char* Name, uint32_t Capacity)
{
    pid_t Group = (pid_t)Pid;
    uint8_t* Mark = Scratch->At;

    char Path[64];
    snprintf(Path, sizeof(Path), "/proc/%ld/cmdline", (long)Group);

    char* Command = PUSH_ALLOC_UNINITIALIZED(Scratch, char, PTY_COMMAND_CAPACITY);
    ssize_t Size = 0;
    int Fd = open(Path, O_RDONLY | O_CLOEXEC);
    if (Fd >= 0) {
        Size = read(Fd, Command, PTY_COMMAND_CAPACITY - 1);
        close(Fd);
    }

    bool Found = false;
    if (Size > 0 && Command[0]) {
        Command[Size] = 0;
        Found = PtyCommandName(Command, Name, Capacity);
    }

    Scratch->At = Mark;
    if (Found)
        return true;

    snprintf(Path, sizeof(Path), "/proc/%ld/comm", (long)Group);

    Fd = open(Path, O_RDONLY | O_CLOEXEC);
    if (Fd < 0)
        return false;

    Size = read(Fd, Name, Capacity - 1);
    close(Fd);

    if (Size <= 0)
        return false;

    if (Name[Size - 1] == '\n')
        --Size;

    Name[Size] = 0;

    return true;
}
