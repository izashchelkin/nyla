#define METRICS_MAGIC 0x4d4c594eu
#define METRICS_VERSION 1
#define METRICS_APP_CAPACITY 32
#define METRICS_NAME_CAPACITY 48
#define METRICS_CAPACITY 128
#define METRICS_EVENT_CAPACITY 4096
#define METRICS_REGION_NAME_CAPACITY 64
#define METRICS_PREFIX "nyla-metrics-"

enum metrics_kind : uint32_t
{
    MetricsKind_None,
    MetricsKind_Counter,
    MetricsKind_Gauge,
    MetricsKind_Event,
};

enum metrics_unit : uint32_t
{
    MetricsUnit_Count,
    MetricsUnit_Nanoseconds,
    MetricsUnit_Bytes,
    MetricsUnit_Millicelsius,
    MetricsUnit_PartsPerMillion,
    MetricsUnit_BytesPerSecond,
};

struct metrics_slot
{
    char     Name[METRICS_NAME_CAPACITY];
    uint32_t Kind;
    uint32_t Unit;
    uint64_t Value;
};

struct metrics_event
{
    uint64_t Time;
    uint32_t Metric;
    uint32_t Reserved;
    int64_t  Value;
};

struct metrics_region
{
    uint32_t      Magic;
    uint32_t      Version;
    uint32_t      Pid;
    uint32_t      Count;
    char          App[METRICS_APP_CAPACITY];
    uint64_t      Created;
    uint64_t      EventWrite;
    metrics_slot  Slots[METRICS_CAPACITY];
    metrics_event Events[METRICS_EVENT_CAPACITY];
};

struct metrics
{
    metrics_region* Region;
};

struct metrics_state
{
    metrics_region        Discard;
    struct metrics_index* Index;
    uint32_t              Serial;
};

static metrics_state* MetricsState;

static void
MetricsStateInit()
{
    if (!MetricsState)
        MetricsState = PUSH_ALLOC(&PermanentAlloc, metrics_state, 1);
}

static bool
MetricsNameValid(const char* Name, uint32_t Capacity)
{
    uint32_t Length = 0;

    for (; Name[Length]; ++Length) {
        char C = Name[Length];
        bool Valid = (C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '-' || C == '_' || C == '.';
        if (!Valid || Length + 1 >= Capacity)
            return false;
    }

    return Length && Name[0] != '.';
}

static void
MetricsDisable(metrics* Metrics)
{
    MetricsStateInit();
    Metrics->Region = &MetricsState->Discard;
}

static uint32_t
MetricsDeclare(metrics* Metrics, const char* Name, metrics_kind Kind, metrics_unit Unit)
{
#ifndef NDEBUG
    bool Valid = MetricsNameValid(Name, METRICS_NAME_CAPACITY);
    DASSERT(Valid);
#endif

    metrics_region* Region = Metrics->Region;
    DASSERT(Region->Count < METRICS_CAPACITY);

    uint32_t Id = Region->Count;
    metrics_slot* Slot = Region->Slots + Id;
    snprintf(Slot->Name, sizeof(Slot->Name), "%s", Name);
    Slot->Kind = Kind;
    Slot->Unit = Unit;
    AtomicStore32(&Region->Count, Id + 1);

    return Id;
}

static void
MetricsAdd(metrics* Metrics, uint32_t Id, uint64_t Delta)
{
    metrics_slot* Slot = Metrics->Region->Slots + Id;
    DASSERT(Slot->Kind == MetricsKind_Counter);

    AtomicStore64(&Slot->Value, Slot->Value + Delta);
}

static void
MetricsSet(metrics* Metrics, uint32_t Id, int64_t Value)
{
    metrics_slot* Slot = Metrics->Region->Slots + Id;
    DASSERT(Slot->Kind == MetricsKind_Gauge);

    AtomicStore64(&Slot->Value, (uint64_t)Value);
}

static void
MetricsEventAt(metrics* Metrics, uint32_t Id, uint64_t Time, int64_t Value)
{
    metrics_region* Region = Metrics->Region;
    DASSERT(Region->Slots[Id].Kind == MetricsKind_Event);

    uint64_t Write = Region->EventWrite;
    AtomicFence();

    metrics_event* Event = Region->Events + Write % METRICS_EVENT_CAPACITY;
    Event->Time = Time;
    Event->Metric = Id;
    Event->Value = Value;
    AtomicStore64(&Region->EventWrite, Write + 1);
}

static void
MetricsEvent(metrics* Metrics, uint32_t Id, int64_t Value)
{
    MetricsEventAt(Metrics, Id, GetMonoTimeNanos(), Value);
}
