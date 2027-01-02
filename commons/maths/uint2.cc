struct uint2
{
    uint32_t x, y;
};

static uint2
operator+(uint2 a, uint2 b)
{
    return uint2{a.x + b.x, a.y + b.y};
}

static uint2
operator-(uint2 a, uint2 b)
{
    return uint2{a.x - b.x, a.y - b.y};
}

static uint2
operator*(uint2 a, uint32_t s)
{
    return uint2{a.x * s, a.y * s};
}

static uint2
operator*(uint32_t s, uint2 a)
{
    return uint2{a.x * s, a.y * s};
}

static uint2
operator/(uint2 a, uint32_t s)
{
    return uint2{a.x / s, a.y / s};
}

static uint2
operator*(uint2 a, uint2 b)
{
    return uint2{a.x * b.x, a.y * b.y};
}

static uint2
operator/(uint2 a, uint2 b)
{
    return uint2{a.x / b.x, a.y / b.y};
}

static uint2&
operator+=(uint2& a, uint2 b)
{
    a.x += b.x;
    a.y += b.y;

    return a;
}

static uint2&
operator-=(uint2& a, uint2 b)
{
    a.x -= b.x;
    a.y -= b.y;

    return a;
}

static uint2&
operator*=(uint2& a, uint32_t s)
{
    a.x *= s;
    a.y *= s;

    return a;
}

static uint2&
operator/=(uint2& a, uint32_t s)
{
    a.x /= s;
    a.y /= s;

    return a;
}

static uint2
MinUv2(uint2 a, uint2 b)
{
    return uint2{MinU32(a.x, b.x), MinU32(a.y, b.y)};
}

static uint2
MaxUv2(uint2 a, uint2 b)
{
    return uint2{MaxU32(a.x, b.x), MaxU32(a.y, b.y)};
}

static uint2
AbsUv2(uint2 a)
{
    return uint2{AbsU32(a.x), AbsU32(a.y)};
}

static uint2
ClampUv2(uint2 a, uint2 Lo, uint2 Hi)
{
    return uint2{ClampU32(a.x, Lo.x, Hi.x), ClampU32(a.y, Lo.y, Hi.y)};
}

static uint32_t
DotUv2(uint2 a, uint2 b)
{
    return a.x * b.x + a.y * b.y;
}
