static char*
ShareExecutableBase(alloc* Scratch, char* Path)
{
    char* Executable = PUSH_ALLOC_UNINITIALIZED(Scratch, char, SHARE_PATH_CAPACITY);
    if (!ShareExecutablePath(Executable))
        return nullptr;

    if (!realpath(Executable, Path))
        return nullptr;

    return strrchr(Path, '/');
}
