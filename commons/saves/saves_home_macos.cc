static bool
SaveBaseDirectory(char* Path)
{
    passwd* User = getpwuid(getuid());
    if (!User || !User->pw_dir)
        return false;

    int Size = snprintf(Path, SAVE_PATH_CAPACITY, "%s/Library/Application Support", User->pw_dir);

    return Size > 0 && Size < SAVE_PATH_CAPACITY;
}
