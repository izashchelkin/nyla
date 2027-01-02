static uint64_t
MetricsRingFileSize(uint64_t Capacity)
{
    return METRICS_RING_HEADER_SIZE + Capacity * sizeof(metrics_record);
}

static bool
MetricsRingValid(metrics_ring_header* Header, uint64_t Size)
{
    if (Size < METRICS_RING_HEADER_SIZE)
        return false;

    if (AtomicLoad32(&Header->Magic) != METRICS_RING_MAGIC || Header->Version != METRICS_RING_VERSION)
        return false;

    return Header->Capacity && MetricsRingFileSize(Header->Capacity) == Size &&
           AtomicLoad32(&Header->SeriesCount) <= METRICS_RING_SERIES_CAPACITY;
}

static metrics_file
MetricsRingMap(metrics_ring* Ring, const char* Path, bool Write)
{
    uint64_t Size = 0;
    uint64_t Id = 0;
    uint8_t* Data = nullptr;
    metrics_file File = MetricsFileMap(Path, Write, &Data, &Size, &Id);
    if (File != MetricsFile_Mapped)
        return File;

    metrics_ring_header* Header = (metrics_ring_header*)Data;
    if (!MetricsRingValid(Header, Size)) {
        MetricsFileUnmap(Data, Size);
        return MetricsFile_Invalid;
    }

    Ring->Header = Header;
    Ring->Records = (metrics_record*)(Data + METRICS_RING_HEADER_SIZE);
    Ring->Size = Size;
    Ring->Id = Id;
    Ring->LastTime = 0;

    return MetricsFile_Mapped;
}

static void
MetricsRingClose(metrics_ring* Ring)
{
    if (Ring->Header)
        MetricsFileUnmap(Ring->Header, Ring->Size);

    *Ring = metrics_ring{};
}

static bool
MetricsRingOpenRead(metrics_ring* Ring, const char* Path)
{
    return MetricsRingMap(Ring, Path, false) == MetricsFile_Mapped;
}

static bool
MetricsRingCreate(const char* Path, uint64_t Capacity)
{
    metrics_ring_header Header{};
    Header.Magic = METRICS_RING_MAGIC;
    Header.Version = METRICS_RING_VERSION;
    Header.Capacity = Capacity;

    return MetricsFileCreate(Path, MetricsRingFileSize(Capacity), &Header, sizeof(Header));
}

static bool
MetricsRingOpenWrite(metrics_ring* Ring, const char* Path, uint64_t Capacity)
{
    for (uint32_t Attempt = 0; Attempt < 2; ++Attempt) {
        metrics_file File = MetricsRingMap(Ring, Path, true);
        if (File == MetricsFile_Failed)
            return false;

        if (File == MetricsFile_Mapped && Ring->Header->Capacity == Capacity) {
            uint64_t Write = Ring->Header->Write;
            if (Write)
                Ring->LastTime = Ring->Records[(Write - 1) % Capacity].Time;

            return true;
        }

        if (File == MetricsFile_Mapped)
            MetricsRingClose(Ring);

        if (!MetricsRingCreate(Path, Capacity))
            return false;
    }

    return false;
}

static uint32_t
MetricsRingSeries(metrics_ring* Ring, const char* Name, uint32_t Kind, uint32_t Unit)
{
    metrics_ring_header* Header = Ring->Header;

    for (uint32_t i = 0; i < Header->SeriesCount; ++i) {
        metrics_series* Series = Header->Series + i;
        if (!strcmp(Series->Name, Name) && Series->Kind == Kind) {
            Series->Unit = Unit;
            return i;
        }
    }

    if (Header->SeriesCount == METRICS_RING_SERIES_CAPACITY)
        return UINT32_MAX;

    uint32_t Id = Header->SeriesCount;
    metrics_series* Series = Header->Series + Id;
    snprintf(Series->Name, sizeof(Series->Name), "%s", Name);
    Series->Kind = Kind;
    Series->Unit = Unit;
    AtomicStore32(&Header->SeriesCount, Id + 1);

    return Id;
}

static void
MetricsRingAppend(metrics_ring* Ring, uint64_t Time, uint32_t Series, int64_t Value)
{
    metrics_ring_header* Header = Ring->Header;
    Time = MAX(Time, Ring->LastTime);
    Ring->LastTime = Time;

    uint64_t Write = Header->Write;
    metrics_record* Record = Ring->Records + Write % Header->Capacity;
    Record->Time = Time;
    Record->Series = Series;
    Record->Reserved = 0;
    Record->Value = Value;
    AtomicStore64(&Header->Write, Write + 1);
}

static uint64_t
MetricsRingFirst(metrics_ring* Ring, uint64_t Write)
{
    uint64_t Capacity = Ring->Header->Capacity;
    uint64_t Margin = Capacity / 16;

    return Write + Margin > Capacity ? Write + Margin - Capacity : 0;
}

static uint64_t
MetricsRingFind(metrics_ring* Ring, uint64_t First, uint64_t Write, uint64_t Time)
{
    uint64_t Capacity = Ring->Header->Capacity;

    while (First < Write) {
        uint64_t Middle = First + (Write - First) / 2;
        if (Ring->Records[Middle % Capacity].Time < Time)
            First = Middle + 1;
        else
            Write = Middle;
    }

    return First;
}
