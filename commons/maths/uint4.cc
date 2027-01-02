struct uint4
{
    uint32_t x, y, z, w;
};

static uint4
operator+(uint4 a, uint4 b)
{
    return uint4{a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w};
}

static uint4
operator-(uint4 a, uint4 b)
{
    return uint4{a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w};
}

static uint4
operator*(uint4 a, uint32_t s)
{
    return uint4{a.x * s, a.y * s, a.z * s, a.w * s};
}

static uint4
operator*(uint32_t s, uint4 a)
{
    return uint4{a.x * s, a.y * s, a.z * s, a.w * s};
}

static uint4
operator/(uint4 a, uint32_t s)
{
    return uint4{a.x / s, a.y / s, a.z / s, a.w / s};
}

static uint4
operator*(uint4 a, uint4 b)
{
    return uint4{a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w};
}

static uint4
operator/(uint4 a, uint4 b)
{
    return uint4{a.x / b.x, a.y / b.y, a.z / b.z, a.w / b.w};
}

static uint4&
operator+=(uint4& a, uint4 b)
{
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;
    a.w += b.w;

    return a;
}

static uint4&
operator-=(uint4& a, uint4 b)
{
    a.x -= b.x;
    a.y -= b.y;
    a.z -= b.z;
    a.w -= b.w;

    return a;
}

static uint4&
operator*=(uint4& a, uint32_t s)
{
    a.x *= s;
    a.y *= s;
    a.z *= s;
    a.w *= s;

    return a;
}

static uint4&
operator/=(uint4& a, uint32_t s)
{
    a.x /= s;
    a.y /= s;
    a.z /= s;
    a.w /= s;

    return a;
}

static uint4
MinUv4(uint4 a, uint4 b)
{
    return uint4{
        MinU32(a.x, b.x),
        MinU32(a.y, b.y),
        MinU32(a.z, b.z),
        MinU32(a.w, b.w),
    };
}

static uint4
MaxUv4(uint4 a, uint4 b)
{
    return uint4{
        MaxU32(a.x, b.x),
        MaxU32(a.y, b.y),
        MaxU32(a.z, b.z),
        MaxU32(a.w, b.w),
    };
}

static uint4
AbsUv4(uint4 a)
{
    return uint4{AbsU32(a.x), AbsU32(a.y), AbsU32(a.z), AbsU32(a.w)};
}

static uint4
ClampUv4(uint4 a, uint4 Lo, uint4 Hi)
{
    return uint4{
        ClampU32(a.x, Lo.x, Hi.x),
        ClampU32(a.y, Lo.y, Hi.y),
        ClampU32(a.z, Lo.z, Hi.z),
        ClampU32(a.w, Lo.w, Hi.w),
    };
}

static uint32_t
DotUv4(uint4 a, uint4 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}
