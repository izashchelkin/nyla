typedef void (*thread_fn)(void* userdata);

static int
ThreadCpuCount(void)
{
    long n = sysconf(_SC_NPROCESSORS_ONLN);

    return n > 0 ? (int)n : 1;
}

struct mutex
{
    pthread_mutex_t Handle;
};

static void
MutexInit(mutex* Mutex)
{
    int Result = pthread_mutex_init(&Mutex->Handle, 0);
    DASSERT(Result == 0);
}

static void
MutexDestroy(mutex* Mutex)
{
    pthread_mutex_destroy(&Mutex->Handle);
}

static void
MutexLock(mutex* Mutex)
{
    pthread_mutex_lock(&Mutex->Handle);
}

static void
MutexUnlock(mutex* Mutex)
{
    pthread_mutex_unlock(&Mutex->Handle);
}

struct thread
{
    pthread_t Handle;
    thread_fn Fn;
    void*     Userdata;
};

static void*
ThreadTrampoline(void* Arg)
{
    thread* Thread = (thread*)Arg;
    Thread->Fn(Thread->Userdata);

    return 0;
}

static void
ThreadInit(thread* Thread, thread_fn Fn, void* Userdata)
{
    Thread->Fn = Fn;
    Thread->Userdata = Userdata;

    int Result = pthread_create(&Thread->Handle, 0, ThreadTrampoline, Thread);
    DASSERT(Result == 0);
}

static void
ThreadJoin(thread* Thread)
{
    int Result = pthread_join(Thread->Handle, 0);
    DASSERT(Result == 0);
}
