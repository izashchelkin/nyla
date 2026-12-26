static bool
PtyArgumentName(alloc* Scratch, pid_t Pid, char* Name, uint32_t Capacity)
{
    int Mib[3]{CTL_KERN, KERN_PROCARGS2, Pid};
    size_t Size = 0;
    if (sysctl(Mib, 3, nullptr, &Size, nullptr, 0) || Size <= sizeof(int))
        return false;

    char* Args = PUSH_ALLOC_UNINITIALIZED(Scratch, char, Size + 1);
    if (sysctl(Mib, 3, Args, &Size, nullptr, 0) || Size <= sizeof(int))
        return false;

    Args[Size] = 0;
    char* At = Args + sizeof(int);
    char* End = Args + Size;
    At += strlen(At);
    while (At < End && !*At)
        ++At;

    return At < End && PtyCommandName(At, Name, Capacity);
}

static bool
PtyForegroundName(pty* Pty, alloc* Scratch, uint32_t Pid, char* Name, uint32_t Capacity)
{
    pid_t Group = (pid_t)Pid;
    uint8_t* Mark = Scratch->At;

    bool Named = PtyArgumentName(Scratch, Group, Name, Capacity);
    Scratch->At = Mark;
    if (Named)
        return true;

    char* Executable = PUSH_ALLOC_UNINITIALIZED(Scratch, char, PTY_COMMAND_CAPACITY);
    bool Found = proc_pidpath(Group, Executable, PTY_COMMAND_CAPACITY) > 0;
    if (Found) {
        char* Base = strrchr(Executable, '/');
        snprintf(Name, Capacity, "%s", Base ? Base + 1 : Executable);
    }

    Scratch->At = Mark;
    if (!Found)
        return proc_name(Group, Name, Capacity) > 0;

    return true;
}
