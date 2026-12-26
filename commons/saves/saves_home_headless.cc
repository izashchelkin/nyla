static const char* HeadlessSaveDirectory;

static void
SetHeadlessSaveDirectory(const char* Path)
{
    HeadlessSaveDirectory = Path;
}

static bool
SaveBaseDirectory(char* Path)
{
    DASSERT(HeadlessSaveDirectory, "call SetHeadlessSaveDirectory before SaveInit");

    int Size = snprintf(Path, SAVE_PATH_CAPACITY, "%s", HeadlessSaveDirectory);

    return Size > 0 && Size < SAVE_PATH_CAPACITY;
}
