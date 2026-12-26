static bool
ShareExecutablePath(char* Executable)
{
    uint32_t Capacity = SHARE_PATH_CAPACITY;

    return _NSGetExecutablePath(Executable, &Capacity) == 0;
}

static share_root*
ShareSystemRoots(alloc* Scratch)
{
    share_root*  Head = nullptr;
    share_root** Tail = &Head;
    char* Root = PUSH_ALLOC_UNINITIALIZED(Scratch, char, SHARE_PATH_CAPACITY);

    passwd* User = getpwuid(getuid());
    if (!User || !User->pw_dir)
        return Head;

    int Size = snprintf(Root, SHARE_PATH_CAPACITY, "%s/Library/Application Support/", User->pw_dir);
    if (Size > 0 && (size_t)Size < SHARE_PATH_CAPACITY)
        AddShareRoot(Scratch, &Tail, Root);

    Size = snprintf(Root, SHARE_PATH_CAPACITY, "%s/pkg", User->pw_dir);
    if (Size <= 0 || (size_t)Size >= SHARE_PATH_CAPACITY)
        return Head;

    DIR* Packages = opendir(Root);
    if (!Packages)
        return Head;

    while (dirent* Entry = readdir(Packages)) {
        if (Entry->d_name[0] == '.')
            continue;

        Size = snprintf(Root, SHARE_PATH_CAPACITY, "%s/pkg/%s/share/", User->pw_dir, Entry->d_name);
        if (Size > 0 && (size_t)Size < SHARE_PATH_CAPACITY)
            AddShareRoot(Scratch, &Tail, Root);
    }

    closedir(Packages);

    return Head;
}
