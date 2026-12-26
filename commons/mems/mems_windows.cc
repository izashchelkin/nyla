static void*
ReserveMemPages(uint64_t Size)
{
    return VirtualAlloc(nullptr, Size, MEM_RESERVE, PAGE_NOACCESS);
}

static void
CommitMemPages(void* Page, uint64_t Size)
{
    void* Result = VirtualAlloc(Page, Size, MEM_COMMIT, PAGE_READWRITE);
    DASSERT(Result == Page);
    MemChargeCommitted(Size);
}

static void
DecommitMemPages(void* Page, uint64_t Size)
{
    bool Ok = VirtualFree(Page, Size, MEM_DECOMMIT) != 0;
    DASSERT(Ok);
    MemUnchargeCommitted(Size);
}

static uint64_t
MemSystemPageSize()
{
    SYSTEM_INFO SysInfo;
    GetNativeSystemInfo(&SysInfo);

    return SysInfo.dwPageSize;
}

typedef void* (WINAPI* mem_virtual_alloc2)(HANDLE, void*, SIZE_T, ULONG, ULONG, void*, ULONG);
typedef void* (WINAPI* mem_map_view3)(HANDLE, HANDLE, void*, ULONG64, SIZE_T, ULONG, ULONG, void*, ULONG);
typedef BOOL (WINAPI* mem_unmap_view_ex)(void*, ULONG);

static mem_virtual_alloc2
MemVirtualAlloc2()
{
    static mem_virtual_alloc2 Fn =
        (mem_virtual_alloc2)GetProcAddress(GetModuleHandleW(L"KernelBase.dll"), "VirtualAlloc2");

    return Fn;
}

static mem_map_view3
MemMapView3()
{
    static mem_map_view3 Fn = (mem_map_view3)GetProcAddress(GetModuleHandleW(L"KernelBase.dll"), "MapViewOfFile3");

    return Fn;
}

static mem_unmap_view_ex
MemUnmapViewEx()
{
    static mem_unmap_view_ex Fn =
        (mem_unmap_view_ex)GetProcAddress(GetModuleHandleW(L"KernelBase.dll"), "UnmapViewOfFileEx");

    return Fn;
}

static bool
MemSupportsSharedChunks()
{
    return MemVirtualAlloc2() && MemMapView3() && MemUnmapViewEx();
}

static void*
ReserveMemChunks(uint64_t Size)
{
    if (!MemSupportsSharedChunks())
        return ReserveMemPages(Size);

    mem_virtual_alloc2 Fn = MemVirtualAlloc2();

    return Fn(nullptr, nullptr, Size, MEM_RESERVE | MEM_RESERVE_PLACEHOLDER, PAGE_NOACCESS, nullptr, 0);
}

static bool
SplitMemPlaceholder(uint8_t* Begin, uint64_t Size)
{
    MEMORY_BASIC_INFORMATION Info{};

    if (!VirtualQuery(Begin, &Info, sizeof(Info)))
        return false;

    uint8_t* Base = (uint8_t*)Info.BaseAddress;
    if (Base < Begin && !VirtualFree(Base, Begin - Base, MEM_RELEASE | MEM_PRESERVE_PLACEHOLDER))
        return false;

    if (!VirtualQuery(Begin, &Info, sizeof(Info)))
        return false;

    if (Info.RegionSize < Size)
        return false;

    return Info.RegionSize == Size || VirtualFree(Begin, Size, MEM_RELEASE | MEM_PRESERVE_PLACEHOLDER);
}

static bool
PrivateMemChunk(uint8_t* Begin)
{
    if (!MemSupportsSharedChunks())
        return Begin != nullptr;

    mem_virtual_alloc2 Fn = MemVirtualAlloc2();

    return SplitMemPlaceholder(Begin, MEMCHUNK_SIZE) &&
           Fn(nullptr, Begin, MEMCHUNK_SIZE, MEM_RESERVE | MEM_REPLACE_PLACEHOLDER, PAGE_NOACCESS, nullptr, 0) == Begin;
}

static void
ReleaseMemChunks(void* Memory, uint64_t Size)
{
    uint8_t* At = (uint8_t*)Memory;
    uint8_t* Limit = At + Size;

    while (At < Limit) {
        MEMORY_BASIC_INFORMATION Info{};

        if (!VirtualQuery(At, &Info, sizeof(Info)))
            abort();

        void* Base = Info.AllocationBase;
        DASSERT(Info.Type != MEM_MAPPED);

        uint8_t* End = (uint8_t*)Info.BaseAddress + Info.RegionSize;

        while (End < Limit) {
            if (!VirtualQuery(End, &Info, sizeof(Info)))
                abort();

            if (Info.AllocationBase != Base)
                break;

            End = (uint8_t*)Info.BaseAddress + Info.RegionSize;
        }

        bool Ok = VirtualFree(Base, 0, MEM_RELEASE) != 0;
        DASSERT(Ok);

        At = End;
    }
}

typedef HANDLE shared_memhandle;

#define SHARED_MEMHANDLE_NONE nullptr

static bool
SharedMemMappable(HANDLE Handle, uint64_t MappedSize)
{
    return MemSupportsSharedChunks();
}

static bool
MapSharedMemPages(HANDLE Handle, uint8_t* Data, uint64_t MappedSize, bool Writable)
{
    mem_map_view3 Fn = MemMapView3();
    bool Split = Fn && SplitMemPlaceholder(Data, MEMCHUNK_SIZE) && SplitMemPlaceholder(Data, MappedSize);
    bool Ok = Split && Fn(Handle, nullptr, Data, 0, MappedSize, MEM_REPLACE_PLACEHOLDER,
                          Writable ? PAGE_READWRITE : PAGE_READONLY, nullptr, 0) == Data;
    if (!Ok && Split && MappedSize < MEMCHUNK_SIZE) {
        bool Restored = VirtualFree(Data, MEMCHUNK_SIZE, MEM_RELEASE | MEM_COALESCE_PLACEHOLDERS) != 0;
        DASSERT(Restored);
    }

    return Ok;
}

static bool
UnmapSharedMemPages(uint8_t* Data, uint64_t Size)
{
    bool Ok = MemUnmapViewEx()(Data, MEM_PRESERVE_PLACEHOLDER) != 0;
    if (Ok && ALIGN_UP(Size, MEMPAGE_SIZE) < MEMCHUNK_SIZE)
        Ok = VirtualFree(Data, MEMCHUNK_SIZE, MEM_RELEASE | MEM_COALESCE_PLACEHOLDERS) != 0;

    return Ok;
}

static bool
CommitSharedMemPages(uint8_t* Begin, uint64_t Size)
{
    return VirtualAlloc(Begin, Size, MEM_COMMIT, PAGE_READWRITE) == Begin;
}

static void
CloseSharedMemHandle(HANDLE Handle)
{
    CloseHandle(Handle);
}

static bool
CreateSharedMemHandles(uint64_t Size, HANDLE* Handle, HANDLE* ReadHandle)
{
    *Handle = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE | SEC_RESERVE, 0, (DWORD)Size, nullptr);
    if (!*Handle)
        return false;

    *ReadHandle = nullptr;
    if (DuplicateHandle(GetCurrentProcess(), *Handle, GetCurrentProcess(), ReadHandle, SECTION_MAP_READ, false, 0))
        return true;

    CloseHandle(*Handle);

    return false;
}
