static void
SaveMakeDirectory(const char* Path)
{
    mkdir(Path, 0700);
}

static bool
SaveFileRead(const char* Path, void* Data, uint64_t Size)
{
    uint64_t Total = 0;

    int File = open(Path, O_RDONLY | O_CLOEXEC);
    if (File < 0)
        return false;

    struct stat Stat{};
    bool Valid = !fstat(File, &Stat) && S_ISREG(Stat.st_mode) && (uint64_t)Stat.st_size == Size;
    ssize_t Count = 0;
    while (Valid && Total < Size && (Count = read(File, (uint8_t*)Data + Total, (size_t)(Size - Total))) > 0)
        Total += (uint64_t)Count;

    close(File);

    return Valid && Total == Size;
}

static bool
SaveFileWrite(const char* Temp, const char* Path, void* Data, uint64_t Size)
{
    uint64_t Total = 0;

    int File = open(Temp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (File < 0)
        return false;

    ssize_t Count = 0;
    while (Total < Size && (Count = write(File, (uint8_t*)Data + Total, (size_t)(Size - Total))) > 0)
        Total += (uint64_t)Count;

    bool Written = Total == Size && !fsync(File);
    close(File);
    if (Written && !rename(Temp, Path))
        return true;

    unlink(Temp);

    return false;
}

static void
SaveFileDelete(const char* Path)
{
    unlink(Path);
}
