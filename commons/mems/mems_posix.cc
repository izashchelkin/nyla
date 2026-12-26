static void*
ReserveMemPages(uint64_t Size)
{
    void* p = mmap(nullptr, Size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    return p == MAP_FAILED ? nullptr : p;
}

static void
CommitMemPages(void* Page, uint64_t Size)
{
    bool Ok = mprotect(Page, Size, PROT_READ | PROT_WRITE) == 0;
    DASSERT(Ok);
    MemChargeCommitted(Size);
}

static void
DecommitMemPages(void* Page, uint64_t Size)
{
    bool Ok = mmap(Page, Size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == Page;
    DASSERT(Ok);
    MemUnchargeCommitted(Size);
}

static uint64_t
MemSystemPageSize()
{
    return (uint64_t)sysconf(_SC_PAGESIZE);
}

static void*
ReserveMemChunks(uint64_t Size)
{
    return ReserveMemPages(Size);
}

static bool
PrivateMemChunk(uint8_t* Begin)
{
    return Begin != nullptr;
}

static void
ReleaseMemChunks(void* Memory, uint64_t Size)
{
    bool Ok = munmap(Memory, Size) == 0;
    DASSERT(Ok);
}

typedef int shared_memhandle;

#define SHARED_MEMHANDLE_NONE -1

static bool
SharedMemMappable(int Handle, uint64_t MappedSize)
{
    struct stat Info{};

    if (fstat(Handle, &Info))
        return false;

    return Info.st_size == (off_t)MappedSize;
}

static bool
MapSharedMemPages(int Handle, uint8_t* Data, uint64_t MappedSize, bool Writable)
{
    return mmap(Data, MappedSize, PROT_READ | (Writable ? PROT_WRITE : 0), MAP_SHARED | MAP_FIXED, Handle, 0) == Data;
}

static bool
UnmapSharedMemPages(uint8_t* Data, uint64_t Size)
{
    return mmap(Data, MEMCHUNK_SIZE, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == Data;
}

static bool
CommitSharedMemPages(uint8_t* Begin, uint64_t Size)
{
    return true;
}

static void
CloseSharedMemHandle(int Handle)
{
    close(Handle);
}

static bool
CreateSharedMemHandles(uint64_t Size, int* Handle, int* ReadHandle)
{
    static uint64_t Serial;
    char Name[96];
    *Handle = -1;

    for (uint32_t Try = 0; Try < 32; ++Try) {
        snprintf(Name, sizeof(Name), "/nyla-mem-%lu-%lu-%llu", (unsigned long)getuid(), (unsigned long)getpid(),
                 (unsigned long long)++Serial);

        *Handle = shm_open(Name, O_RDWR | O_CREAT | O_EXCL, 0600);
        if (*Handle >= 0)
            break;

        if (errno != EEXIST)
            break;
    }

    if (*Handle < 0)
        return false;

    *ReadHandle = shm_open(Name, O_RDONLY, 0);
    bool Ok = shm_unlink(Name) == 0;
    Ok = Ok && *ReadHandle >= 0 && fcntl(*Handle, F_SETFD, FD_CLOEXEC) == 0 &&
         fcntl(*ReadHandle, F_SETFD, FD_CLOEXEC) == 0 && ftruncate(*Handle, Size) == 0;
    if (Ok)
        return true;

    close(*Handle);
    if (*ReadHandle >= 0)
        close(*ReadHandle);

    return false;
}
