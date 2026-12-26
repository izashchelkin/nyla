static bool
ShareExecutablePath(char* Executable)
{
    ssize_t Length = readlink("/proc/self/exe", Executable, SHARE_PATH_CAPACITY - 1);
    if (Length <= 0 || (size_t)Length >= SHARE_PATH_CAPACITY - 1)
        return false;

    Executable[Length] = 0;

    return true;
}

static share_root*
ShareSystemRoots(alloc* Scratch)
{
    share_root*  Head = nullptr;
    share_root** Tail = &Head;
    char* Root = PUSH_ALLOC_UNINITIALIZED(Scratch, char, SHARE_PATH_CAPACITY);

    passwd* User = getpwuid(getuid());
    if (User && User->pw_dir) {
        int Size = snprintf(Root, SHARE_PATH_CAPACITY, "%s/.local/share/", User->pw_dir);
        if (Size > 0 && (size_t)Size < SHARE_PATH_CAPACITY)
            AddShareRoot(Scratch, &Tail, Root);
    }

    AddShareRoot(Scratch, &Tail, "/usr/share/");

    return Head;
}
