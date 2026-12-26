static bool
SaveBaseDirectory(char* Path)
{
    passwd* User = getpwuid(getuid());
    if (!User || !User->pw_dir)
        return false;

    int Size = snprintf(Path, SAVE_PATH_CAPACITY, "%s/.local/share", User->pw_dir);

    return Size > 0 && Size < SAVE_PATH_CAPACITY;
}
