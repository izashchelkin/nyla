#define METRICS_RING_MAGIC 0x524d594eu
#define METRICS_RING_VERSION 1
#define METRICS_RING_SERIES_CAPACITY 256
#define METRICS_RING_HEADER_SIZE ((uint64_t)16 << 10)
#define METRICS_RING_CAPACITY ((uint64_t)1 << 23)
#define METRICS_RING_SUFFIX ".ring"
#define METRICS_PATH_CAPACITY 1024
#define METRICS_POLL_NS 50000000ull
#define METRICS_HEARTBEAT_NS 1000000000ull

enum metrics_file
{
    MetricsFile_Mapped,
    MetricsFile_Missing,
    MetricsFile_Invalid,
    MetricsFile_Failed,
};

struct metrics_series
{
    char     Name[METRICS_NAME_CAPACITY];
    uint32_t Kind;
    uint32_t Unit;
};

struct metrics_record
{
    uint64_t Time;
    uint32_t Series;
    uint32_t Reserved;
    int64_t  Value;
};

struct metrics_ring_header
{
    uint32_t       Magic;
    uint32_t       Version;
    uint32_t       SeriesCount;
    uint32_t       Reserved;
    uint64_t       Capacity;
    uint64_t       Write;
    metrics_series Series[METRICS_RING_SERIES_CAPACITY];
};

struct metrics_ring
{
    metrics_ring_header* Header;
    metrics_record*      Records;
    uint64_t             Size;
    uint64_t             Id;
    uint64_t             LastTime;
};

static_assert(sizeof(metrics_ring_header) <= METRICS_RING_HEADER_SIZE);

static bool
MetricsRingName(const char* File, char* Name)
{
    size_t Length = strlen(File);
    size_t Suffix = sizeof(METRICS_RING_SUFFIX) - 1;
    if (Length <= Suffix || Length - Suffix >= METRICS_APP_CAPACITY || strcmp(File + Length - Suffix, METRICS_RING_SUFFIX))
        return false;

    snprintf(Name, METRICS_APP_CAPACITY, "%.*s", (int)(Length - Suffix), File);
    return true;
}
