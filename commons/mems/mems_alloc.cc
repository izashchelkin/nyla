static byteview
AcquireMemChunk()
{
    byteview Chunk = ClaimMemChunk();
    if (Chunk.Data && !PrivateMemChunk(Chunk.Data)) {
        ReleaseMemChunkSlot(Chunk.Data);
        Chunk = byteview{};
    }

    DASSERT(Chunk.Data);

    return Chunk;
}

struct shared_memchunk
{
    const uint8_t*   Data;
    uint8_t*         Writable;
    uint64_t         Size;
    uint64_t         Committed;
    shared_memhandle ReadHandle;
};

static bool
MapSharedMemChunk(shared_memchunk* Chunk, shared_memhandle Handle, uint64_t Size, bool Writable)
{
    DASSERT(!Chunk->Data);

    if (!Size || Size > MEMCHUNK_SIZE)
        return false;

    uint64_t MappedSize = ALIGN_UP(Size, MEMPAGE_SIZE);
    if (!SharedMemMappable(Handle, MappedSize))
        return false;

    byteview Slot = ClaimMemChunk();
    if (!Slot.Data)
        return false;

    if (!MapSharedMemPages(Handle, Slot.Data, MappedSize, Writable)) {
        ReleaseMemChunkSlot(Slot.Data);

        return false;
    }

    Chunk->Data       = Slot.Data;
    Chunk->Writable   = Writable ? Slot.Data : nullptr;
    Chunk->Size       = Size;
    Chunk->ReadHandle = SHARED_MEMHANDLE_NONE;

    return true;
}

static bool
ImportSharedMemChunk(shared_memchunk* Chunk, shared_memhandle Handle, uint64_t Size)
{
    return MapSharedMemChunk(Chunk, Handle, Size, false);
}

static bool
CreateSharedMemChunk(shared_memchunk* Chunk, uint64_t Size)
{
    DASSERT(!Chunk->Data);

    if (!Size || Size > MEMCHUNK_SIZE)
        return false;

    shared_memhandle Handle = SHARED_MEMHANDLE_NONE;
    shared_memhandle ReadHandle = SHARED_MEMHANDLE_NONE;
    if (!CreateSharedMemHandles(ALIGN_UP(Size, MEMPAGE_SIZE), &Handle, &ReadHandle))
        return false;

    bool Ok = MapSharedMemChunk(Chunk, Handle, Size, true);

    CloseSharedMemHandle(Handle);

    if (!Ok) {
        CloseSharedMemHandle(ReadHandle);

        return false;
    }

    Chunk->ReadHandle = ReadHandle;

    return true;
}

static bool
CommitSharedMemChunk(shared_memchunk* Chunk, uint64_t Size)
{
    if (!Chunk->Writable)
        return false;

    if (Size > Chunk->Size)
        return false;

    uint64_t End = ALIGN_UP(Size, MEMPAGE_SIZE);
    if (End <= Chunk->Committed)
        return true;

    if (!CommitSharedMemPages(Chunk->Writable + Chunk->Committed, End - Chunk->Committed))
        return false;

    MemChargeCommitted(End - Chunk->Committed);
    Chunk->Committed = End;

    return true;
}

static void
CloseSharedMemChunk(shared_memchunk* Chunk)
{
    if (!Chunk->Data)
        return;

    bool Ok = UnmapSharedMemPages((uint8_t*)Chunk->Data, Chunk->Size);

    if (Chunk->ReadHandle != SHARED_MEMHANDLE_NONE)
        CloseSharedMemHandle(Chunk->ReadHandle);

#ifndef NDEBUG
    DASSERT(Ok);
#endif

    MemUnchargeCommitted(Chunk->Committed);

    if (Ok)
        ReleaseMemChunkSlot(Chunk->Data);

    *Chunk = shared_memchunk{};
}

struct alloc
{
    uint8_t* At;
    uint8_t* Begin;
    uint8_t* End;
    uint8_t* CommitedEnd;
};

static alloc PermanentAlloc;

static bool
InitMemories()
{
    ASSERT_ALWAYS(MemSystemPageSize() == MEMPAGE_SIZE);

    uint8_t* Begin = (uint8_t*)ReserveMemChunks(MEMCHUNK_SIZE * MEMCHUNK_COUNT);
    if (!Begin)
        return false;

    if (!PrivateMemChunk(Begin)) {
        ReleaseMemChunks(Begin, MEMCHUNK_SIZE * MEMCHUNK_COUNT);

        return false;
    }

    PermanentAlloc = alloc{};
    PermanentAlloc.At = PermanentAlloc.Begin = PermanentAlloc.CommitedEnd = Begin;
    PermanentAlloc.End = Begin + MEMCHUNK_SIZE;
    CommitMemPages(Begin, ALIGN_UP(sizeof(memories), MEMPAGE_SIZE));
    PermanentAlloc.At += sizeof(memories);
    PermanentAlloc.CommitedEnd = Begin + ALIGN_UP(sizeof(memories), MEMPAGE_SIZE);
    Mems = (memories*)Begin;
    *Mems = memories{};
    Mems->ChunksBegin = Begin;
    Mems->ChunksOwned[0] = 1;

    return true;
}

static alloc
CreateAllocAt(void* Mem, uint64_t MemSize)
{
    alloc Ret{};
    Ret.Begin = (uint8_t*)Mem;
    Ret.End = ((uint8_t*)Mem) + MemSize;
    Ret.At = Ret.Begin;
    Ret.CommitedEnd = Ret.End;

    return Ret;
}

static alloc
AllocAlloc(uint64_t MaxSize)
{
    DASSERT(MaxSize <= MEMCHUNK_SIZE);

    alloc Ret{};
    Ret.Begin = AcquireMemChunk().Data;
    Ret.End = Ret.Begin + MaxSize;
    Ret.At = Ret.Begin;
    Ret.CommitedEnd = Ret.At;

    return Ret;
}

static uint8_t*
PushAllocUninitialized(alloc* Alloc, uint64_t Size, uint64_t Count, uint64_t Align)
{
    Alloc->At = ALIGN_UP(Alloc->At, Align);

    uint8_t* Ret = Alloc->At;
    Alloc->At += Count * Size;

    DASSERT(Alloc->At <= Alloc->End);

    if (Alloc->At > Alloc->CommitedEnd) {
        uint8_t* OldCommitedEnd = Alloc->CommitedEnd ? Alloc->CommitedEnd : Alloc->Begin;
        Alloc->CommitedEnd = ALIGN_UP(Alloc->At, MEMPAGE_SIZE);

        CommitMemPages(OldCommitedEnd, Alloc->CommitedEnd - OldCommitedEnd);
    }

    return Ret;
}

static uint8_t*
PushAlloc(alloc* Alloc, uint64_t Size, uint64_t Count, uint64_t Align)
{
    uint8_t* Ret = PushAllocUninitialized(Alloc, Size, Count, Align);

    if (Count)
        memset(Ret, 0, Count * Size);

    return Ret;
}

#define PUSH_ALLOC(Alloc, type, count) (type*)PushAlloc(Alloc, sizeof(type), (count), alignof(type))
#define PUSH_ALLOC_UNINITIALIZED(Alloc, type, count) (type*)PushAllocUninitialized(Alloc, sizeof(type), (count), alignof(type))

static void
RewindAlloc(alloc* Alloc)
{
    Alloc->At = Alloc->Begin;
}

static void
ResetAlloc(alloc* Alloc)
{
    if (Alloc->CommitedEnd > Alloc->Begin)
        DecommitMemPages(Alloc->Begin, Alloc->CommitedEnd - Alloc->Begin);

    RewindAlloc(Alloc);
    Alloc->CommitedEnd = Alloc->Begin;
}

static void
FreeAlloc(alloc* Alloc)
{
    ResetAlloc(Alloc);
}

static void
NullTerminate(alloc* Alloc, byteview* String)
{
    if (String->Data[String->Size - 1]) {
        uint8_t* Buffer = PUSH_ALLOC(Alloc, uint8_t, String->Size + 1);
        memcpy(Buffer, String->Data, String->Size);
        String->Data = Buffer;
        String->Data[String->Size] = 0;
    }
}

static void
Swizzle3(void* Out, uint32_t Count, byteview a, uint32_t AComponentSize, byteview b, uint32_t BComponentSize,
         byteview c, uint32_t CComponentSize)
{
    uint32_t Stride = AComponentSize + BComponentSize + CComponentSize;

    for (uint32_t i = 0; i < Count; ++i) {
        uint8_t* Dst = ((uint8_t*)Out) + (Stride * i);
        memcpy(Dst, a.Data + (AComponentSize * i), AComponentSize);

        Dst += AComponentSize;
        memcpy(Dst, b.Data + (BComponentSize * i), BComponentSize);

        Dst += BComponentSize;
        memcpy(Dst, c.Data + (CComponentSize * i), CComponentSize);
    }
}

static void*
Insert(void* Arr, uint64_t ArrCapacity, uint64_t ArrCount, uint64_t ElemSize, uint64_t InsertIndex)
{
    DASSERT(Arr && ElemSize && InsertIndex <= ArrCount && ArrCount < ArrCapacity);

    if (InsertIndex < ArrCount) {
        memmove(((uint8_t*)Arr) + (InsertIndex + 1) * ElemSize, ((uint8_t*)Arr) + InsertIndex * ElemSize,
                (ArrCount - InsertIndex) * ElemSize);
    }

    void* Ret = ((uint8_t*)Arr) + InsertIndex * ElemSize;
    memset(Ret, 0, ElemSize);

    return Ret;
}

#define INSERT(arr, arrCapacity, arrCount, insertIndex) \
    ((decltype((arr) + 0))Insert((arr), (arrCapacity), (arrCount)++, sizeof *(arr), (insertIndex)))


#define SHARE_PATH_CAPACITY 4096

typedef bool share_file_accept(void* Context, uint8_t* Data, uint64_t Size);

struct share_root
{
    share_root* Next;
    char        Path[SHARE_PATH_CAPACITY];
};

static void
AddShareRoot(alloc* Scratch, share_root*** Tail, const char* Path)
{
    if (strlen(Path) >= SHARE_PATH_CAPACITY)
        return;

    share_root* Root = PUSH_ALLOC_UNINITIALIZED(Scratch, share_root, 1);
    Root->Next = nullptr;
    strcpy(Root->Path, Path);

    **Tail = Root;
    *Tail  = &Root->Next;
}
