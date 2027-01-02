#define PI 3.141592653589793

#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#define MAX(a, b) (((a) > (b)) ? (a) : (b))
#define CLAMP(x, low, high) (((x) < (low)) ? (low) : (((x) > (high)) ? (high) : (x)))
#define CEIL_DIV(a, b) ((((a) + (b) - 1)) / (b))

#define ALIGN_UP(val, align) ((decltype(val))(((uintptr_t)(val) + (align) - 1) & ~((uintptr_t)(align) - 1)))

#define S(str) str, strlen(str)

static float
AbsF32(float v)
{
    return Abs32(v);
}

static double
AbsF64(double v)
{
    return Abs64(v);
}

static bool
IsFiniteF32(float v)
{
    return AbsF32(v) <= 3.402823466e+38f;
}

static int32_t
AbsI32(int32_t v)
{
    return v < 0 ? (int32_t)(0u - (uint32_t)v) : v;
}

static uint32_t
AbsU32(uint32_t v)
{
    return v;
}

static int64_t
AbsI64(int64_t v)
{
    return v < 0 ? (int64_t)(0u - (uint64_t)v) : v;
}

static uint64_t
AbsU64(uint64_t v)
{
    return v;
}

static float
MinF32(float a, float b)
{
    return a < b ? a : b;
}

static double
MinF64(double a, double b)
{
    return a < b ? a : b;
}

static int32_t
MinI32(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

static uint32_t
MinU32(uint32_t a, uint32_t b)
{
    return a < b ? a : b;
}

static int64_t
MinI64(int64_t a, int64_t b)
{
    return a < b ? a : b;
}

static uint64_t
MinU64(uint64_t a, uint64_t b)
{
    return a < b ? a : b;
}

static float
MaxF32(float a, float b)
{
    return a > b ? a : b;
}

static double
MaxF64(double a, double b)
{
    return a > b ? a : b;
}

static int32_t
MaxI32(int32_t a, int32_t b)
{
    return a > b ? a : b;
}

static uint32_t
MaxU32(uint32_t a, uint32_t b)
{
    return a > b ? a : b;
}

static int64_t
MaxI64(int64_t a, int64_t b)
{
    return a > b ? a : b;
}

static uint64_t
MaxU64(uint64_t a, uint64_t b)
{
    return a > b ? a : b;
}

static float
ClampF32(float v, float Lo, float Hi)
{
    return MinF32(MaxF32(v, Lo), Hi);
}

static double
ClampF64(double v, double Lo, double Hi)
{
    return MinF64(MaxF64(v, Lo), Hi);
}

static int32_t
ClampI32(int32_t v, int32_t Lo, int32_t Hi)
{
    return MinI32(MaxI32(v, Lo), Hi);
}

static uint32_t
ClampU32(uint32_t v, uint32_t Lo, uint32_t Hi)
{
    return MinU32(MaxU32(v, Lo), Hi);
}

static int64_t
ClampI64(int64_t v, int64_t Lo, int64_t Hi)
{
    return MinI64(MaxI64(v, Lo), Hi);
}

static uint64_t
ClampU64(uint64_t v, uint64_t Lo, uint64_t Hi)
{
    return MinU64(MaxU64(v, Lo), Hi);
}

static float
DiffOfProductsF32(float a, float b, float c, float d)
{
    float cd    = c * d;
    float Error = MulAdd32(-c, d, cd);
    float Diff  = MulAdd32(a, b, -cd);

    return Diff + Error;
}

static double
DiffOfProductsF64(double a, double b, double c, double d)
{
    double cd    = c * d;
    double Error = MulAdd64(-c, d, cd);
    double Diff  = MulAdd64(a, b, -cd);

    return Diff + Error;
}

static uint32_t
HashCombine32(uint32_t Seed, uint32_t v)
{
    Seed ^= v + 0x9E3779B9u + (Seed << 6) + (Seed >> 2);

    return Seed;
}

static uint64_t
HashCombine64(uint64_t Seed, uint64_t v)
{
    Seed ^= v + 0x9E3779B97F4A7C15ull + (Seed << 12) + (Seed >> 4);

    return Seed;
}

static uint32_t
HashBytes32(void* Bytes, uint32_t Count)
{
    uint32_t h = 0x811C9DC5u;

    for (uint64_t i = 0; i < Count; ++i)
        h = (h ^ ((uint8_t*)Bytes)[i]) * 0x01000193u;

    return h;
}

static uint64_t
HashBytes64(void* Bytes, uint32_t Count)
{
    uint64_t h = 0xCBF29CE484222325ull;

    for (uint64_t i = 0; i < Count; ++i)
        h = (h ^ ((uint8_t*)Bytes)[i]) * 0x100000001B3ull;

    return h;
}
