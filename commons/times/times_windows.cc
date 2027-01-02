static uint64_t
GetThreadCpuTimeMicros()
{
    FILETIME Created{}, Exited{}, Kernel{}, User{};
    BOOL Result = GetThreadTimes(GetCurrentThread(), &Created, &Exited, &Kernel, &User);
    DASSERT(Result);

    uint64_t KernelTicks = ((uint64_t)Kernel.dwHighDateTime << 32) | Kernel.dwLowDateTime;
    uint64_t UserTicks = ((uint64_t)User.dwHighDateTime << 32) | User.dwLowDateTime;

    return (KernelTicks + UserTicks) / 10;
}

static uint64_t
GetPerformanceFreq()
{
    static LARGE_INTEGER freq;

    if (!freq.QuadPart)
        QueryPerformanceFrequency(&freq);

    return freq.QuadPart;
}

static uint64_t
GetPerformanceTicks()
{
    LARGE_INTEGER Counter;
    QueryPerformanceCounter(&Counter);

    return Counter.QuadPart;
}

static uint64_t
TicksTo(uint64_t Ticks, uint64_t Scale)
{
    uint64_t Hi;
    uint64_t Lo = UMul128(Ticks, Scale, &Hi);
    uint64_t Rem;

    return UDiv128(Hi, Lo, GetPerformanceFreq(), &Rem);
}

static uint64_t
GetMonoTimeMillis()
{
    return TicksTo(GetPerformanceTicks(), 1'000ULL);
}

static uint64_t
GetMonoTimeMicros()
{
    return TicksTo(GetPerformanceTicks(), 1'000'000ULL);
}

static uint64_t
GetMonoTimeNanos()
{
    return TicksTo(GetPerformanceTicks(), 1'000'000'000ULL);
}

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

static void
SleepMicros(uint64_t Micros)
{
    thread_local HANDLE Timer = nullptr;
    if (!Timer) {
        Timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    }

    if (Timer) {
        LARGE_INTEGER Due;
        Due.QuadPart = -(LONGLONG)(Micros * 10ull);

        if (SetWaitableTimer(Timer, &Due, 0, nullptr, nullptr, FALSE)) {
            WaitForSingleObject(Timer, INFINITE);
            return;
        }
    }

    Sleep((DWORD)((Micros + 999ull) / 1000ull));
}
