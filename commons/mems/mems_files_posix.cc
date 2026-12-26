static bool
FileMap(alloc* Scratch, const char* Path, uint8_t** Data, uint64_t* Size)
{
    int File = open(Path, O_RDONLY | O_CLOEXEC);
    if (File < 0)
        return false;

    struct stat Stat{};
    bool Sized = !fstat(File, &Stat) && S_ISREG(Stat.st_mode) && Stat.st_size > 0 && (uint64_t)Stat.st_size <= SIZE_MAX;
    uint8_t* Mapped = (uint8_t*)MAP_FAILED;
    if (Sized)
        Mapped = (uint8_t*)mmap(nullptr, (size_t)Stat.st_size, PROT_READ, MAP_PRIVATE, File, 0);

    close(File);
    if (Mapped == MAP_FAILED)
        return false;

    *Data = Mapped;
    *Size = (uint64_t)Stat.st_size;

    return true;
}

static bool
FileRead(alloc* Scratch, const char* Path, uint64_t Capacity, uint8_t** Data, uint64_t* Size)
{
    uint8_t* Buffer = PUSH_ALLOC_UNINITIALIZED(Scratch, uint8_t, Capacity);
    uint64_t Total = 0;

    int File = open(Path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (File < 0)
        return false;

    struct stat Stat{};
    if (fstat(File, &Stat) || !S_ISREG(Stat.st_mode)) {
        close(File);
        return false;
    }

    ssize_t Count = 0;
    while (Total < Capacity && (Count = read(File, Buffer + Total, (size_t)(Capacity - Total))) > 0)
        Total += (uint64_t)Count;

    close(File);

    *Data = Buffer;
    *Size = Total;

    return Total > 0;
}

static void
FileUnmap(uint8_t* Data, uint64_t Size)
{
    munmap(Data, (size_t)Size);
}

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
