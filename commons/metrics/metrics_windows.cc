#define METRICS_INDEX_CAPACITY 256
#define METRICS_INDEX_NAME "Local\\" METRICS_PREFIX "index"

struct metrics_index
{
    uint64_t Slots[METRICS_INDEX_CAPACITY];
};

static metrics_index*
MetricsIndexOpen()
{
    MetricsStateInit();
    if (MetricsState->Index)
        return MetricsState->Index;

    HANDLE Mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(metrics_index),
                                        METRICS_INDEX_NAME);
    if (!Mapping)
        return nullptr;

    MetricsState->Index = (metrics_index*)MapViewOfFile(Mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(metrics_index));

    return MetricsState->Index;
}

static void
MetricsRegionName(char* Name, uint32_t Capacity, uint32_t Pid, uint32_t Serial)
{
    snprintf(Name, Capacity, "Local\\" METRICS_PREFIX "%u-%u", Pid, Serial);
}

static void
MetricsOpen(metrics* Metrics, const char* App)
{
#ifndef NDEBUG
    bool Valid = MetricsNameValid(App, METRICS_APP_CAPACITY);
    DASSERT(Valid);
#endif

    MetricsStateInit();
    Metrics->Region = &MetricsState->Discard;

    char Name[96];
    snprintf(Name, sizeof(Name), "Local\\" METRICS_PREFIX "app-%s", App);
    HANDLE Owner = CreateMutexA(nullptr, FALSE, Name);
    if (!Owner)
        return;

    metrics_index* Index = GetLastError() == ERROR_ALREADY_EXISTS ? nullptr : MetricsIndexOpen();
    if (!Index) {
        CloseHandle(Owner);
        return;
    }

    uint32_t Pid = (uint32_t)GetCurrentProcessId();
    uint32_t Id = MetricsState->Serial++;
    MetricsRegionName(Name, sizeof(Name), Pid, Id);
    HANDLE Mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(metrics_region), Name);
    bool Fresh = Mapping && GetLastError() != ERROR_ALREADY_EXISTS;
    void* Data = Fresh ? MapViewOfFile(Mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(metrics_region)) : nullptr;
    if (!Data) {
        if (Mapping)
            CloseHandle(Mapping);

        CloseHandle(Owner);
        return;
    }

    metrics_region* Region = (metrics_region*)Data;
    Region->Version = METRICS_VERSION;
    Region->Pid = Pid;
    Region->Created = GetMonoTimeNanos();
    snprintf(Region->App, sizeof(Region->App), "%s", App);
    AtomicStore32(&Region->Magic, METRICS_MAGIC);
    Metrics->Region = Region;

    uint64_t Entry = (uint64_t)Pid << 32 | Id;
    for (uint32_t i = 0; i < METRICS_INDEX_CAPACITY; ++i) {
        if (!AtomicCas64(Index->Slots + i, 0, Entry))
            return;
    }
}
