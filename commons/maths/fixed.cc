struct fixed32
{
    int32_t Value;
};

#define FIXED32_SHIFT 16
#define FIXED32_ONE (1 << FIXED32_SHIFT)

static fixed32
Fixed32FromInt(int32_t v)
{
    return fixed32{(int32_t)((int64_t)v * FIXED32_ONE)};
}

static fixed32
Fixed32FromFloat(float v)
{
    return fixed32{(int32_t)Round32(v * (float)FIXED32_ONE)};
}

static float
Fixed32ToFloat(fixed32 v)
{
    return (float)v.Value / (float)FIXED32_ONE;
}

static int32_t
Fixed32ToInt(fixed32 v)
{
    return v.Value / FIXED32_ONE;
}

static fixed32
Fixed32Floor(fixed32 v)
{
    return fixed32{v.Value & ~(FIXED32_ONE - 1)};
}

static fixed32
Fixed32Ceil(fixed32 v)
{
    return fixed32{(int32_t)(((uint32_t)v.Value + (uint32_t)(FIXED32_ONE - 1)) & ~(uint32_t)(FIXED32_ONE - 1))};
}

static bool
operator==(fixed32 a, fixed32 b)
{
    return a.Value == b.Value;
}

static bool
operator!=(fixed32 a, fixed32 b)
{
    return a.Value != b.Value;
}

static bool
operator<(fixed32 a, fixed32 b)
{
    return a.Value < b.Value;
}

static bool
operator>(fixed32 a, fixed32 b)
{
    return a.Value > b.Value;
}

static bool
operator<=(fixed32 a, fixed32 b)
{
    return a.Value <= b.Value;
}

static bool
operator>=(fixed32 a, fixed32 b)
{
    return a.Value >= b.Value;
}

static fixed32
operator+(fixed32 a, fixed32 b)
{
    return fixed32{(int32_t)((uint32_t)a.Value + (uint32_t)b.Value)};
}

static fixed32
operator-(fixed32 a, fixed32 b)
{
    return fixed32{(int32_t)((uint32_t)a.Value - (uint32_t)b.Value)};
}

static fixed32
operator-(fixed32 a)
{
    return fixed32{(int32_t)(0u - (uint32_t)a.Value)};
}

static fixed32
operator*(fixed32 a, fixed32 b)
{
    return fixed32{(int32_t)(((int64_t)a.Value * (int64_t)b.Value) >> FIXED32_SHIFT)};
}

static fixed32
operator/(fixed32 a, fixed32 b)
{
    if (b.Value == 0)
        return fixed32{0};

    return fixed32{(int32_t)(((int64_t)a.Value * FIXED32_ONE) / b.Value)};
}

static fixed32&
operator+=(fixed32& a, fixed32 b)
{
    a = a + b;

    return a;
}

static fixed32&
operator-=(fixed32& a, fixed32 b)
{
    a = a - b;

    return a;
}

static fixed32&
operator*=(fixed32& a, fixed32 b)
{
    a = a * b;

    return a;
}

static fixed32&
operator/=(fixed32& a, fixed32 b)
{
    a = a / b;

    return a;
}
