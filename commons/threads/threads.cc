typedef void (*thread_range_fn)(void* Userdata, int Begin, int End);

#define THREAD_POOL_MAX 32

struct thread_pool
{
    struct worker
    {
        thread_pool* Pool;
        int          Index;
    };

    thread          Threads[THREAD_POOL_MAX];
    worker          Workers[THREAD_POOL_MAX];
    int             WorkerCount;
    thread_range_fn Fn;
    void*           Userdata;
    int             Count;
    uint32_t        Epoch;
    uint32_t        Done;
    uint32_t        Shutdown;
};

using thread_worker = thread_pool::worker;

static void
ThreadPoolWorker(void* Userdata)
{
    thread_worker* Worker = (thread_worker*)Userdata;
    thread_pool* Pool = Worker->Pool;
    int Index = Worker->Index;
    uint32_t Seen = 0;

    for (;;) {
        uint32_t Epoch;
        int Participants = Pool->WorkerCount + 1;

        while ((Epoch = AtomicLoad32(&Pool->Epoch)) == Seen) {
            if (AtomicLoad32(&Pool->Shutdown))
                return;

            CpuRelax();
        }

        Seen = Epoch;

        int Begin = Index * Pool->Count / Participants;
        int End = (Index + 1) * Pool->Count / Participants;
        if (Begin < End)
            Pool->Fn(Pool->Userdata, Begin, End);

        AtomicAdd32(&Pool->Done, 1);
    }
}

static void
ThreadPoolInit(thread_pool* Pool, int Workers)
{
    if (Workers > THREAD_POOL_MAX)
        Workers = THREAD_POOL_MAX;

    if (Workers < 0)
        Workers = 0;

    Pool->WorkerCount = Workers;
    Pool->Fn = 0;
    Pool->Userdata = 0;
    Pool->Count = 0;
    Pool->Epoch = 0;
    Pool->Done = 0;
    Pool->Shutdown = 0;

    for (int i = 0; i < Workers; ++i) {
        Pool->Workers[i].Pool = Pool;
        Pool->Workers[i].Index = i;
        ThreadInit(&Pool->Threads[i], ThreadPoolWorker, &Pool->Workers[i]);
    }
}

static void
ThreadPoolDestroy(thread_pool* Pool)
{
    AtomicStore32(&Pool->Shutdown, 1);

    for (int i = 0; i < Pool->WorkerCount; ++i)
        ThreadJoin(&Pool->Threads[i]);

    Pool->WorkerCount = 0;
}

static void
ThreadPoolParallelFor(thread_pool* Pool, thread_range_fn Fn, void* Userdata, int Count)
{
    if (Pool->WorkerCount <= 0) {
        Fn(Userdata, 0, Count);
        return;
    }

    if (Count <= 0) {
        Fn(Userdata, 0, Count);
        return;
    }

    Pool->Fn = Fn;
    Pool->Userdata = Userdata;
    Pool->Count = Count;

    AtomicStore32(&Pool->Done, 0);
    AtomicStore32(&Pool->Epoch, Pool->Epoch + 1);

    int Participants = Pool->WorkerCount + 1;
    int Begin = Pool->WorkerCount * Count / Participants;
    int End = (Pool->WorkerCount + 1) * Count / Participants;
    if (Begin < End)
        Fn(Userdata, Begin, End);

    while (AtomicLoad32(&Pool->Done) < (uint32_t)Pool->WorkerCount)
        CpuRelax();
}
