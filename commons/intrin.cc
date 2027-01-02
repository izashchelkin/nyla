#ifdef DEVICE_PROFILE_STM32H523

extern "C" void*
memcpy(void* Destination, const void* Source, size_t Size)
{
    uint8_t* To = (uint8_t*)Destination;
    uint8_t* From = (uint8_t*)Source;

    for (size_t i = 0; i < Size; ++i)
        To[i] = From[i];

    return Destination;
}

extern "C" void*
memmove(void* Destination, const void* Source, size_t Size)
{
    uint8_t* To = (uint8_t*)Destination;
    uint8_t* From = (uint8_t*)Source;

    if (To < From) {
        for (size_t i = 0; i < Size; ++i)
            To[i] = From[i];
    } else {
        for (size_t i = Size; i; --i)
            To[i - 1] = From[i - 1];
    }

    return Destination;
}

extern "C" void*
memset(void* Destination, int Value, size_t Size)
{
    uint8_t* To = (uint8_t*)Destination;

    for (size_t i = 0; i < Size; ++i)
        To[i] = (uint8_t)Value;

    return Destination;
}

extern "C" int
memcmp(const void* Left, const void* Right, size_t Size)
{
    uint8_t* A = (uint8_t*)Left;
    uint8_t* B = (uint8_t*)Right;

    for (size_t i = 0; i < Size; ++i) {
        if (A[i] != B[i])
            return A[i] < B[i] ? -1 : 1;
    }

    return 0;
}

extern "C" void
__aeabi_memcpy(void* Destination, const void* Source, size_t Size)
{
    memcpy(Destination, Source, Size);
}

extern "C" void
__aeabi_memcpy4(void* Destination, const void* Source, size_t Size)
{
    memcpy(Destination, Source, Size);
}

extern "C" void
__aeabi_memcpy8(void* Destination, const void* Source, size_t Size)
{
    memcpy(Destination, Source, Size);
}

extern "C" void
__aeabi_memmove(void* Destination, const void* Source, size_t Size)
{
    memmove(Destination, Source, Size);
}

extern "C" void
__aeabi_memmove4(void* Destination, const void* Source, size_t Size)
{
    memmove(Destination, Source, Size);
}

extern "C" void
__aeabi_memmove8(void* Destination, const void* Source, size_t Size)
{
    memmove(Destination, Source, Size);
}

extern "C" void
__aeabi_memset(void* Destination, size_t Size, int Value)
{
    memset(Destination, Value, Size);
}

extern "C" void
__aeabi_memset4(void* Destination, size_t Size, int Value)
{
    memset(Destination, Value, Size);
}

extern "C" void
__aeabi_memset8(void* Destination, size_t Size, int Value)
{
    memset(Destination, Value, Size);
}

extern "C" void
__aeabi_memclr(void* Destination, size_t Size)
{
    memset(Destination, 0, Size);
}

extern "C" void
__aeabi_memclr4(void* Destination, size_t Size)
{
    memset(Destination, 0, Size);
}

extern "C" void
__aeabi_memclr8(void* Destination, size_t Size)
{
    memset(Destination, 0, Size);
}

#define REG32(Address) (*(volatile uint32_t*)(Address))

alignas(1024) static uint32_t CortexmVectors[DEVICE_VECTORS];

static void
CortexmUnexpected()
{
    asm volatile("bkpt 0");

    while (true) {
    }
}

#else

#define LOG(fmt, ...) fprintf(stderr, fmt "\n", ##__VA_ARGS__)

#ifdef NDEBUG
#define DLOG(fmt, ...) ((void)0)
#else
#define DLOG(fmt, ...) LOG(fmt, ##__VA_ARGS__)
#endif

static void
AssertFailed(const char* File, int Line, const char* Cond, const char* Fmt, ...)
{
    char Message[1024];
    Message[0] = 0;

    if (Fmt) {
        va_list Args;
        va_start(Args, Fmt);
        vsnprintf(Message, sizeof(Message), Fmt, Args);
        va_end(Args);
    }

    fprintf(stderr, "%s:%d: assertion failed: %s%s%s\n", File, Line, Cond, Message[0] ? " | " : "", Message);

    FILE* AssertLog = fopen("assert.log", "a");
    if (AssertLog) {
        fprintf(AssertLog, "%s:%d: assertion failed: %s%s%s\n", File, Line, Cond, Message[0] ? " | " : "", Message);
        fclose(AssertLog);
    }

#if defined(_WIN32)
    _set_abort_behavior(0, _WRITE_ABORT_MSG);
#endif
    abort();
}

#define ASSERT_ALWAYS(cond, ...)                                     \
    do {                                                             \
        if (!(cond)) [[unlikely]]                                    \
            AssertFailed(__FILE__, __LINE__, #cond, "" __VA_ARGS__); \
    } while (0)

#ifndef NDEBUG
#define DASSERT(cond, ...) ASSERT_ALWAYS(cond __VA_OPT__(, ) __VA_ARGS__)
#elif defined(_MSC_VER)
#define DASSERT(cond, ...) __assume(cond)
#else
#define DASSERT(cond, ...) [[assume(cond)]]
#endif

#define COUNT(arr) (sizeof((arr)) / sizeof((arr)[0]))

#if !defined(__aarch64__) && !defined(__AVX2__) && !defined(DEVICE_PROFILE_SWITCH1)
#error x64 needs -mavx2 -mfma or /arch:AVX2, only the Switch1 profile uses SSE2
#endif

#endif

static uint32_t
BitScanReverse32(uint32_t n)
{
#ifdef __GNUC__
    return 31u - (uint32_t)__builtin_clz(n);
#else
    unsigned long Index;
    _BitScanReverse(&Index, (unsigned long)n);

    return (uint32_t)Index;
#endif
}

static uint32_t
ByteSwap32(uint32_t Val)
{
#ifdef __GNUC__
    return __builtin_bswap32(Val);
#else
    return _byteswap_ulong(Val);
#endif
}

static float
Abs32(float x)
{
#ifdef __GNUC__
    return __builtin_fabsf(x);
#else
    return _mm_cvtss_f32(_mm_andnot_ps(_mm_set_ss(-0.0f), _mm_set_ss(x)));
#endif
}

static double
Abs64(double x)
{
#ifdef __GNUC__
    return __builtin_fabs(x);
#else
    return _mm_cvtsd_f64(_mm_andnot_pd(_mm_set_sd(-0.0), _mm_set_sd(x)));
#endif
}

static float
MulAdd32(float a, float b, float c)
{
#ifdef __GNUC__
    return __builtin_fmaf(a, b, c);
#elif defined(__AVX2__)
    return _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(a), _mm_set_ss(b), _mm_set_ss(c)));
#else
    return fmaf(a, b, c);
#endif
}

static double
MulAdd64(double a, double b, double c)
{
#ifdef __GNUC__
    return __builtin_fma(a, b, c);
#elif defined(__AVX2__)
    return _mm_cvtsd_f64(_mm_fmadd_sd(_mm_set_sd(a), _mm_set_sd(b), _mm_set_sd(c)));
#else
    return fma(a, b, c);
#endif
}

#ifndef DEVICE_PROFILE_STM32H523

static uint32_t
BitScanForward32(uint32_t n)
{
#ifdef __GNUC__
    return (uint32_t)__builtin_ctz(n);
#else
    unsigned long Index;
    _BitScanForward(&Index, (unsigned long)n);

    return (uint32_t)Index;
#endif
}

static uint32_t
BitScanForward64(uint64_t n)
{
#ifdef __GNUC__
    return (uint32_t)__builtin_ctzll(n);
#else
    unsigned long Index;
    ::_BitScanForward64(&Index, n);

    return (uint32_t)Index;
#endif
}

// static uint64_t BitScanReverse64(uint64_t n)

static float
Floor32(float x)
{
#ifdef __GNUC__
    return __builtin_floorf(x);
#elif defined(__AVX2__)
    return _mm_cvtss_f32(_mm_round_ss(_mm_setzero_ps(), _mm_set_ss(x), _MM_FROUND_TO_NEG_INF | _MM_FROUND_NO_EXC));
#else
    return floorf(x);
#endif
}

static double
Floor64(double x)
{
#ifdef __GNUC__
    return __builtin_floor(x);
#elif defined(__AVX2__)
    return _mm_cvtsd_f64(_mm_round_sd(_mm_setzero_pd(), _mm_set_sd(x), _MM_FROUND_TO_NEG_INF | _MM_FROUND_NO_EXC));
#else
    return floor(x);
#endif
}

static float
Ceil32(float x)
{
#ifdef __GNUC__
    return __builtin_ceilf(x);
#elif defined(__AVX2__)
    return _mm_cvtss_f32(_mm_round_ss(_mm_setzero_ps(), _mm_set_ss(x), _MM_FROUND_TO_POS_INF | _MM_FROUND_NO_EXC));
#else
    return ceilf(x);
#endif
}

static float
Trunc32(float x)
{
#ifdef __GNUC__
    return __builtin_truncf(x);
#elif defined(__AVX2__)
    return _mm_cvtss_f32(_mm_round_ss(_mm_setzero_ps(), _mm_set_ss(x), _MM_FROUND_TO_ZERO | _MM_FROUND_NO_EXC));
#else
    return truncf(x);
#endif
}

static double
Trunc64(double x)
{
#ifdef __GNUC__
    return __builtin_trunc(x);
#elif defined(__AVX2__)
    return _mm_cvtsd_f64(_mm_round_sd(_mm_setzero_pd(), _mm_set_sd(x), _MM_FROUND_TO_ZERO | _MM_FROUND_NO_EXC));
#else
    return trunc(x);
#endif
}

static float
Round32(float x)
{
#ifdef __aarch64__
    return __builtin_roundf(x);
#else
    return Trunc32(x + copysignf(0.49999997f, x));
#endif
}

static double
Round64(double x)
{
#ifdef __aarch64__
    return __builtin_round(x);
#else
    return Trunc64(x + copysign(0.49999999999999994, x));
#endif
}

static int64_t
LRound(double x)
{
    return (int64_t)Round64(x);
}

static float
Sqrt32(float x)
{
#ifdef __GNUC__
    return __builtin_sqrtf(x);
#else
    return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x)));
#endif
}

static double
Sqrt64(double x)
{
#ifdef __GNUC__
    return __builtin_sqrt(x);
#else
    __m128d Value = _mm_set_sd(x);

    return _mm_cvtsd_f64(_mm_sqrt_sd(Value, Value));
#endif
}

static bool
AddOverflow64(int64_t a, int64_t b, int64_t* Result)
{
#ifdef __GNUC__
    return __builtin_add_overflow(a, b, Result);
#else
    int64_t Sum = (int64_t)((uint64_t)a + (uint64_t)b);
    *Result     = Sum;

    return ((a ^ Sum) & (b ^ Sum)) < 0;
#endif
}

static bool
SubOverflow64(int64_t a, int64_t b, int64_t* Result)
{
#ifdef __GNUC__
    return __builtin_sub_overflow(a, b, Result);
#else
    int64_t Difference = (int64_t)((uint64_t)a - (uint64_t)b);
    *Result            = Difference;

    return ((a ^ b) & (a ^ Difference)) < 0;
#endif
}

static bool
MulOverflow64(int64_t a, int64_t b, int64_t* Result)
{
#ifdef __GNUC__
    return __builtin_mul_overflow(a, b, Result);
#else
    int64_t Hi;
    *Result = _mul128(a, b, &Hi);

    return Hi != (*Result >> 63);
#endif
}

#ifdef _WIN32
static uint64_t
UMul128(uint64_t a, uint64_t b, uint64_t* Hi)
{
#ifdef __GNUC__
    unsigned __int128 Res = (unsigned __int128)a * b;
    *Hi = (uint64_t)(Res >> 64);

    return (uint64_t)Res;
#else
    return _umul128(a, b, Hi);
#endif
}

static uint64_t
UDiv128(uint64_t Hi, uint64_t Lo, uint64_t Divisor, uint64_t* Reminder)
{
#ifdef __GNUC__
    uint64_t Quotient;
    __asm__("divq %[Divisor]" : "=a"(Quotient), "=d"(*Reminder) : [Divisor] "r"(Divisor), "a"(Lo), "d"(Hi) : "cc");

    return Quotient;
#else
    return _udiv128(Hi, Lo, Divisor, Reminder);
#endif
}
#endif

static uint32_t
AtomicLoad32(const uint32_t* p)
{
#ifdef __GNUC__
    return __atomic_load_n(p, __ATOMIC_ACQUIRE);
#else
    uint32_t Value = *(const volatile uint32_t*)p;
    _ReadWriteBarrier();

    return Value;
#endif
}

static void
AtomicStore32(uint32_t* p, uint32_t v)
{
#ifdef __GNUC__
    __atomic_store_n(p, v, __ATOMIC_RELEASE);
#else
    _ReadWriteBarrier();
    *(volatile uint32_t*)p = v;
#endif
}

#ifdef __GNUC__
static_assert(__atomic_always_lock_free(sizeof(uint64_t), nullptr));
#endif

static uint64_t
AtomicLoad64(const uint64_t* p)
{
#ifdef __GNUC__
    return __atomic_load_n(p, __ATOMIC_ACQUIRE);
#else
    static_assert(sizeof(void*) == 8);

    uint64_t Value = *(const volatile uint64_t*)p;
    _ReadWriteBarrier();

    return Value;
#endif
}

static void
AtomicStore64(uint64_t* p, uint64_t v)
{
#ifdef __GNUC__
    __atomic_store_n(p, v, __ATOMIC_RELEASE);
#else
    _ReadWriteBarrier();
    *(volatile uint64_t*)p = v;
#endif
}

static void
AtomicFence()
{
#ifdef __GNUC__
    __atomic_thread_fence(__ATOMIC_ACQ_REL);
#else
    _ReadWriteBarrier();
#endif
}

static uint64_t
AtomicCas64(uint64_t* p, uint64_t Expected, uint64_t Desired)
{
#ifdef __GNUC__
    __atomic_compare_exchange_n(p, &Expected, Desired, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);

    return Expected;
#else
    return (uint64_t)_InterlockedCompareExchange64((volatile long long*)p, (long long)Desired, (long long)Expected);
#endif
}

static uint32_t
AtomicAdd32(uint32_t* p, uint32_t v)
{
#ifdef __GNUC__
    return __atomic_fetch_add(p, v, __ATOMIC_ACQ_REL);
#else
    return (uint32_t)_InterlockedExchangeAdd((volatile long*)p, (long)v);
#endif
}

static void
CpuRelax(void)
{
#ifdef __aarch64__
    __asm__ __volatile__("yield" ::: "memory");
#else
    _mm_pause();
#endif
}

#ifdef __AVX2__
static uint32_t
MaskEqualOr32x8(uint32_t* Values, uint32_t Or, uint32_t Target)
{
    __m256i Combined = _mm256_or_si256(_mm256_loadu_si256((__m256i*)Values), _mm256_set1_epi32((int)Or));
    __m256i Matches = _mm256_cmpeq_epi32(Combined, _mm256_set1_epi32((int)Target));

    return (uint32_t)_mm256_movemask_ps(_mm256_castsi256_ps(Matches));
}
#elif defined(__aarch64__)
static uint32_t
MaskEqualOr32x8(uint32_t* Values, uint32_t Or, uint32_t Target)
{
    uint32x4_t Folding = vdupq_n_u32(Or);
    uint32x4_t Needle = vdupq_n_u32(Target);
    uint32x4_t Low = vceqq_u32(vorrq_u32(vld1q_u32(Values), Folding), Needle);
    uint32x4_t High = vceqq_u32(vorrq_u32(vld1q_u32(Values + 4), Folding), Needle);
    uint16x8_t Matches = vcombine_u16(vmovn_u32(Low), vmovn_u32(High));
    uint16x8_t Bits = vcombine_u16(vcreate_u16(0x0008000400020001), vcreate_u16(0x0080004000200010));

    return vaddvq_u16(vandq_u16(Matches, Bits));
}
#endif

#endif
