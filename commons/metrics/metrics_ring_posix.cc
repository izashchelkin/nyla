static uint64_t
MetricsWallNanos()
{
    timespec Wall{};
    clock_gettime(CLOCK_REALTIME, &Wall);

    return (uint64_t)Wall.tv_sec * 1000000000ull + (uint64_t)Wall.tv_nsec;
}

static bool
MetricsStateDirectory(char* Path, uint32_t Capacity)
{
    passwd* User = getpwuid(getuid());
    if (!User || !User->pw_dir)
        return false;

    snprintf(Path, Capacity, "%s/.local", User->pw_dir);
    mkdir(Path, 0755);
    snprintf(Path, Capacity, "%s/.local/state", User->pw_dir);
    mkdir(Path, 0755);
    snprintf(Path, Capacity, "%s/.local/state/nyla-metrics", User->pw_dir);
    mkdir(Path, 0755);

    struct stat Info{};
    return stat(Path, &Info) == 0 && S_ISDIR(Info.st_mode);
}

static metrics_file
MetricsFileMap(const char* Path, bool Write, uint8_t** Data, uint64_t* Size, uint64_t* Id)
{
    int Fd = open(Path, Write ? O_RDWR | O_CLOEXEC : O_RDONLY | O_CLOEXEC);
    if (Fd < 0)
        return errno == ENOENT ? MetricsFile_Missing : MetricsFile_Failed;

    struct stat Info{};
    bool Known = fstat(Fd, &Info) == 0;
    if (Known && Write && Info.st_size > 0 && !MetricsFileReserve(Fd, (uint64_t)Info.st_size)) {
        close(Fd);
        return MetricsFile_Failed;
    }

    void* Mapped = Known && Info.st_size > 0
                       ? mmap(nullptr, (size_t)Info.st_size, Write ? PROT_READ | PROT_WRITE : PROT_READ, MAP_SHARED, Fd, 0)
                       : MAP_FAILED;
    close(Fd);

    if (Known && Info.st_size == 0)
        return MetricsFile_Invalid;

    if (Mapped == MAP_FAILED)
        return MetricsFile_Failed;

    *Data = (uint8_t*)Mapped;
    *Size = (uint64_t)Info.st_size;
    *Id = (uint64_t)Info.st_ino;

    return MetricsFile_Mapped;
}

static void
MetricsFileUnmap(void* Data, uint64_t Size)
{
    munmap(Data, (size_t)Size);
}

static bool
MetricsFileId(const char* Path, uint64_t* Id)
{
    struct stat Info{};
    if (stat(Path, &Info) != 0)
        return false;

    *Id = (uint64_t)Info.st_ino;
    return true;
}

static bool
MetricsFileCreate(const char* Path, uint64_t Size, void* Data, uint32_t DataSize)
{
    char Temp[METRICS_PATH_CAPACITY];
    snprintf(Temp, sizeof(Temp), "%s.%u", Path, (unsigned)getpid());

    int Fd = open(Temp, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (Fd < 0)
        return false;

    bool Written = MetricsFileReserve(Fd, Size) && pwrite(Fd, Data, DataSize, 0) == (ssize_t)DataSize;
    close(Fd);

    if (!Written || rename(Temp, Path) != 0) {
        unlink(Temp);
        return false;
    }

    return true;
}

static uint32_t
MetricsListRings(const char* Directory, char (*Names)[METRICS_APP_CAPACITY], uint32_t Capacity)
{
    DIR* Handle = opendir(Directory);
    if (!Handle)
        return 0;

    uint32_t Count = 0;
    for (dirent* Entry = readdir(Handle); Entry && Count < Capacity; Entry = readdir(Handle)) {
        if (MetricsRingName(Entry->d_name, Names[Count]))
            ++Count;
    }

    closedir(Handle);

    return Count;
}
