struct byteview
{
    uint8_t* Data;
    uint64_t Size;
};

#define BYTEVIEW(a) (byteview{(uint8_t*)a, sizeof(*a)})

static byteview
operator""_s(const char* str, size_t len)
{
    return byteview{(uint8_t*)str, len};
}

static int
CompareBytes(byteview* A, byteview* B)
{
    uint64_t Size = A->Size < B->Size ? A->Size : B->Size;
    int Diff = Size ? memcmp(A->Data, B->Data, Size) : 0;
    if (Diff)
        return Diff;

    if (A->Size != B->Size)
        return A->Size < B->Size ? -1 : 1;

    return 0;
}

struct mem_budget
{
    uint64_t Committed;
    uint64_t Gpu;
};

static mem_budget MemBudget;

static void
MemCheckBudget()
{
    uint64_t Used = MemBudget.Committed + MemBudget.Gpu;
    uint64_t Limit = DeviceGetLimits().MemoryBudget;
    DASSERT(!Limit || Used <= Limit, "memory budget exceeded: %llu of %llu bytes",
            (unsigned long long)Used, (unsigned long long)Limit);
}

static void
MemChargeCommitted(uint64_t Size)
{
    MemBudget.Committed += Size;
    MemCheckBudget();
}

static void
MemUnchargeCommitted(uint64_t Size)
{
    DASSERT(Size <= MemBudget.Committed);
    MemBudget.Committed -= Size;
}

static void
MemChargeGpu(uint64_t Size)
{
    MemBudget.Gpu += Size;
    MemCheckBudget();
}

static void
MemUnchargeGpu(uint64_t Size)
{
    DASSERT(Size <= MemBudget.Gpu);
    MemBudget.Gpu -= Size;
}

#ifndef MEMPAGE_SIZE
#define MEMPAGE_SIZE ((uint64_t)4 << 10)
#endif
#define MEMCHUNK_SIZE ((uint64_t)256 << 20)
#define MEMCHUNK_COUNT ((uint64_t)4 << 10)

struct memories
{
    uint8_t* ChunksBegin;
    uint64_t ChunksOwned[MEMCHUNK_COUNT / 64];
    uint64_t SharedSerial;
};

memories* Mems;

static byteview
ClaimMemChunk()
{
    for (uint64_t i = 0; i < COUNT(Mems->ChunksOwned); ++i) {
        if (Mems->ChunksOwned[i] != UINT64_MAX) {
            uint32_t Index = BitScanForward64(~Mems->ChunksOwned[i]);
            Mems->ChunksOwned[i] |= ((uint64_t)1) << Index;

            byteview Ret{};
            Ret.Data = Mems->ChunksBegin + (MEMCHUNK_SIZE * ((i * 64) + Index));
            Ret.Size = MEMCHUNK_SIZE;

            return Ret;
        }
    }

    return byteview{};
}

static void
ReleaseMemChunkSlot(const uint8_t* Begin)
{
    uint64_t Index = (Begin - Mems->ChunksBegin) / MEMCHUNK_SIZE;
    DASSERT(Index < MEMCHUNK_COUNT && Begin == Mems->ChunksBegin + Index * MEMCHUNK_SIZE);
    DASSERT(Mems->ChunksOwned[Index / 64] & ((uint64_t)1 << (Index % 64)));

    Mems->ChunksOwned[Index / 64] &= ~((uint64_t)1 << (Index % 64));
}
