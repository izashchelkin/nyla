static uint64_t
GetThreadCpuTimeMicros()
{
    timespec Time{};
    int Result = clock_gettime(CLOCK_THREAD_CPUTIME_ID, &Time);
    DASSERT(Result == 0);

    return (uint64_t)Time.tv_sec * 1000000 + (uint64_t)Time.tv_nsec / 1000;
}

static uint64_t
GetMonoTimeMillis()
{
    timespec Ts{};
    int Result = clock_gettime(CLOCK_MONOTONIC_RAW, &Ts);
    DASSERT(Result == 0);

    return Ts.tv_sec * 1'000 + Ts.tv_nsec / 1'000'000;
}

static uint64_t
GetMonoTimeMicros()
{
    timespec Ts{};
    int Result = clock_gettime(CLOCK_MONOTONIC_RAW, &Ts);
    DASSERT(Result == 0);

    return Ts.tv_sec * 1'000'000 + Ts.tv_nsec / 1'000;
}

static uint64_t
GetMonoTimeNanos()
{
    timespec Ts{};
    int Result = clock_gettime(CLOCK_MONOTONIC_RAW, &Ts);
    DASSERT(Result == 0);

    return Ts.tv_sec * 1'000'000'000 + Ts.tv_nsec;
}

static wall_clock_time
GetWallTime()
{
    timespec Ts{};
    int Result = clock_gettime(CLOCK_REALTIME, &Ts);
    DASSERT(Result == 0);

    time_t t = (time_t)Ts.tv_sec;
    tm Local_tm;
    localtime_r(&t, &Local_tm);

    wall_clock_time Ret{};
    Ret.Year = (uint32_t)(Local_tm.tm_year + 1900);
    Ret.Month = (uint32_t)(Local_tm.tm_mon + 1);
    Ret.Day = (uint32_t)Local_tm.tm_mday;
    Ret.Hour = (uint32_t)Local_tm.tm_hour;
    Ret.Minute = (uint32_t)Local_tm.tm_min;
    Ret.Second = (uint32_t)Local_tm.tm_sec;
    Ret.Millisecond = (uint32_t)(Ts.tv_nsec / 1'000'000);

    return Ret;
}

static void
SleepMicros(uint64_t Micros)
{
    while (Micros > 0) {
        useconds_t Chunk = Micros > 1'000'000ull ? 1'000'000u : (useconds_t)Micros;
        usleep(Chunk);
        Micros -= Chunk;
    }
}
