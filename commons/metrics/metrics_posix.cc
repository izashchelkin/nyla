static void
MetricsRegionName(char* Name, uint32_t Capacity, uint32_t Pid, uint32_t Serial)
{
    snprintf(Name, Capacity, "/" METRICS_PREFIX "%u-%u-%u", (unsigned)getuid(), Pid, Serial);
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

    int Owner = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (Owner < 0)
        return;

    sockaddr_un Address{};
    Address.sun_family = AF_UNIX;
    int Length = snprintf(Address.sun_path + 1, sizeof(Address.sun_path) - 1, METRICS_PREFIX "%u-%s", (unsigned)getuid(), App);
    if (bind(Owner, (sockaddr*)&Address, offsetof(sockaddr_un, sun_path) + 1 + Length) < 0) {
        close(Owner);
        return;
    }

    char Name[64];
    MetricsRegionName(Name, sizeof(Name), (uint32_t)getpid(), MetricsState->Serial++);
    int Fd = shm_open(Name, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (Fd < 0) {
        close(Owner);
        return;
    }

    void* Data = posix_fallocate(Fd, 0, sizeof(metrics_region)) == 0
                     ? mmap(nullptr, sizeof(metrics_region), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, Fd, 0)
                     : MAP_FAILED;
    close(Fd);

    if (Data == MAP_FAILED) {
        shm_unlink(Name);
        close(Owner);
        return;
    }

    metrics_region* Region = (metrics_region*)Data;
    Region->Version = METRICS_VERSION;
    Region->Pid = (uint32_t)getpid();
    Region->Created = GetMonoTimeNanos();
    snprintf(Region->App, sizeof(Region->App), "%s", App);
    AtomicStore32(&Region->Magic, METRICS_MAGIC);
    Metrics->Region = Region;
}
