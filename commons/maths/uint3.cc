struct uint3
{
    uint32_t x, y, z;
};

static uint3
operator+(uint3 a, uint3 b)
{
    return uint3{a.x + b.x, a.y + b.y, a.z + b.z};
}

static uint3
operator-(uint3 a, uint3 b)
{
    return uint3{a.x - b.x, a.y - b.y, a.z - b.z};
}

static uint3
operator*(uint3 a, uint32_t s)
{
    return uint3{a.x * s, a.y * s, a.z * s};
}

static uint3
operator*(uint32_t s, uint3 a)
{
    return uint3{a.x * s, a.y * s, a.z * s};
}

static uint3
operator/(uint3 a, uint32_t s)
{
    return uint3{a.x / s, a.y / s, a.z / s};
}

static uint3
operator*(uint3 a, uint3 b)
{
    return uint3{a.x * b.x, a.y * b.y, a.z * b.z};
}

static uint3
operator/(uint3 a, uint3 b)
{
    return uint3{a.x / b.x, a.y / b.y, a.z / b.z};
}

static uint3&
operator+=(uint3& a, uint3 b)
{
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;

    return a;
}

static uint3&
operator-=(uint3& a, uint3 b)
{
    a.x -= b.x;
    a.y -= b.y;
    a.z -= b.z;

    return a;
}

static uint3&
operator*=(uint3& a, uint32_t s)
{
    a.x *= s;
    a.y *= s;
    a.z *= s;

    return a;
}

static uint3&
operator/=(uint3& a, uint32_t s)
{
    a.x /= s;
    a.y /= s;
    a.z /= s;

    return a;
}

static uint3
MinUv3(uint3 a, uint3 b)
{
    return uint3{MinU32(a.x, b.x), MinU32(a.y, b.y), MinU32(a.z, b.z)};
}

static uint3
MaxUv3(uint3 a, uint3 b)
{
    return uint3{MaxU32(a.x, b.x), MaxU32(a.y, b.y), MaxU32(a.z, b.z)};
}

static uint3
AbsUv3(uint3 a)
{
    return uint3{AbsU32(a.x), AbsU32(a.y), AbsU32(a.z)};
}

static uint3
ClampUv3(uint3 a, uint3 Lo, uint3 Hi)
{
    return uint3{
        ClampU32(a.x, Lo.x, Hi.x),
        ClampU32(a.y, Lo.y, Hi.y),
        ClampU32(a.z, Lo.z, Hi.z),
    };
}

static uint32_t
DotUv3(uint3 a, uint3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static uint3
CrossUv3(uint3 a, uint3 b)
{
    return uint3{
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}
