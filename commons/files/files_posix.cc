struct dir_scan
{
    DIR* Dir;
};

static bool
PathKind(const char* Path, uint32_t* Kind)
{
    struct stat Stat{};
    if (lstat(Path, &Stat)) {
        *Kind = PATH_MISSING;
        return errno == ENOENT || errno == ENOTDIR;
    }

    if (S_ISDIR(Stat.st_mode))
        *Kind = PATH_DIRECTORY;
    else if (S_ISREG(Stat.st_mode))
        *Kind = PATH_FILE;
    else
        *Kind = S_ISLNK(Stat.st_mode) ? PATH_LINK : PATH_OTHER;

    return true;
}

static bool
FileExists(const char* Path)
{
    return !access(Path, F_OK);
}

static bool
MakeDirs(char* Path)
{
    for (char* At = Path + 1; *At; ++At) {
        if (*At != '/')
            continue;

        *At = 0;
        mkdir(Path, 0755);
        *At = '/';
    }

    struct stat Stat{};

    return (!mkdir(Path, 0755) || errno == EEXIST) && !stat(Path, &Stat) && S_ISDIR(Stat.st_mode);
}

static bool
MoveOver(const char* From, const char* To)
{
    return !rename(From, To);
}

static bool
MoveNew(const char* From, const char* To)
{
    if (link(From, To))
        return false;

    unlink(From);

    return true;
}

static bool
DirOpen(dir_scan* Scan, const char* Path, bool* Missing)
{
    Scan->Dir = opendir(Path);
    *Missing = !Scan->Dir && errno == ENOENT;

    return Scan->Dir;
}

static bool
DirNext(dir_scan* Scan, char* Name, uint64_t Capacity, bool* Done)
{
    while (true) {
        errno = 0;
        struct dirent* Entry = readdir(Scan->Dir);
        if (!Entry) {
            *Done = true;
            return !errno;
        }

        if (!strcmp(Entry->d_name, ".") || !strcmp(Entry->d_name, ".."))
            continue;

        if (strlen(Entry->d_name) >= Capacity) {
            errno = ENAMETOOLONG;
            return false;
        }

        strcpy(Name, Entry->d_name);

        return true;
    }
}

static void
DirClose(dir_scan* Scan)
{
    closedir(Scan->Dir);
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

static bool
FileDelete(const char* Path)
{
    return !unlink(Path) || errno == ENOENT || errno == ENOTDIR;
}
