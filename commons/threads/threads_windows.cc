typedef void (*thread_fn)(void* userdata);

static int
ThreadCpuCount(void)
{
    SYSTEM_INFO Info;
    GetSystemInfo(&Info);

    return (int)Info.dwNumberOfProcessors;
}

struct mutex
{
    SRWLOCK Handle;
};

static void
MutexInit(mutex* Mutex)
{
    InitializeSRWLock(&Mutex->Handle);
}

static void
MutexDestroy(mutex* Mutex)
{
    (void)Mutex;
}

static void
MutexLock(mutex* Mutex)
{
    AcquireSRWLockExclusive(&Mutex->Handle);
}

static void
MutexUnlock(mutex* Mutex)
{
    ReleaseSRWLockExclusive(&Mutex->Handle);
}

struct thread
{
    HANDLE    Handle;
    thread_fn Fn;
    void*     Userdata;
};

static DWORD WINAPI
ThreadTrampoline(LPVOID Arg)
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
    Thread->Handle = CreateThread(0, 0, ThreadTrampoline, Thread, 0, 0);
    DASSERT(Thread->Handle);
}

static void
ThreadJoin(thread* Thread)
{
    DWORD Result = WaitForSingleObject(Thread->Handle, INFINITE);
    DASSERT(Result == WAIT_OBJECT_0);

    CloseHandle(Thread->Handle);
}
