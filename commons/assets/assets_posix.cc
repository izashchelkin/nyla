typedef int asset_file;

static bool
AssetFileOpen(const char* Path, int* File, uint64_t* Size)
{
    *File = open(Path, O_RDONLY | O_CLOEXEC);
    if (*File < 0)
        return false;

    struct stat Stat{};
    *Size = !fstat(*File, &Stat) && S_ISREG(Stat.st_mode) ? (uint64_t)Stat.st_size : 0;

    return true;
}

static uint64_t
AssetFileRead(int File, uint8_t* Data, uint64_t Size)
{
    uint64_t Total = 0;
    ssize_t Count = 0;
    while (Total < Size && (Count = read(File, Data + Total, (size_t)(Size - Total))) > 0)
        Total += (uint64_t)Count;

    return Total;
}

static void
AssetFileClose(int File)
{
    close(File);
}
