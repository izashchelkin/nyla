struct int3
{
    int32_t x, y, z;
};

static int3
operator+(int3 a, int3 b)
{
    return int3{a.x + b.x, a.y + b.y, a.z + b.z};
}

static int3
operator-(int3 a, int3 b)
{
    return int3{a.x - b.x, a.y - b.y, a.z - b.z};
}

static int3
operator-(int3 a)
{
    return int3{-a.x, -a.y, -a.z};
}

static int3
operator*(int3 a, int32_t s)
{
    return int3{a.x * s, a.y * s, a.z * s};
}

static int3
operator*(int32_t s, int3 a)
{
    return int3{a.x * s, a.y * s, a.z * s};
}

static int3
operator/(int3 a, int32_t s)
{
    return int3{a.x / s, a.y / s, a.z / s};
}

static int3
operator*(int3 a, int3 b)
{
    return int3{a.x * b.x, a.y * b.y, a.z * b.z};
}

static int3
operator/(int3 a, int3 b)
{
    return int3{a.x / b.x, a.y / b.y, a.z / b.z};
}

static int3&
operator+=(int3& a, int3 b)
{
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;

    return a;
}

static int3&
operator-=(int3& a, int3 b)
{
    a.x -= b.x;
    a.y -= b.y;
    a.z -= b.z;

    return a;
}

static int3&
operator*=(int3& a, int32_t s)
{
    a.x *= s;
    a.y *= s;
    a.z *= s;

    return a;
}

static int3&
operator/=(int3& a, int32_t s)
{
    a.x /= s;
    a.y /= s;
    a.z /= s;

    return a;
}

static int3
MinIv3(int3 a, int3 b)
{
    return int3{MinI32(a.x, b.x), MinI32(a.y, b.y), MinI32(a.z, b.z)};
}

static int3
MaxIv3(int3 a, int3 b)
{
    return int3{MaxI32(a.x, b.x), MaxI32(a.y, b.y), MaxI32(a.z, b.z)};
}

static int3
AbsIv3(int3 a)
{
    return int3{AbsI32(a.x), AbsI32(a.y), AbsI32(a.z)};
}

static int3
ClampIv3(int3 a, int3 Lo, int3 Hi)
{
    return int3{
        ClampI32(a.x, Lo.x, Hi.x),
        ClampI32(a.y, Lo.y, Hi.y),
        ClampI32(a.z, Lo.z, Hi.z),
    };
}

static int32_t
DotIv3(int3 a, int3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static int3
CrossIv3(int3 a, int3 b)
{
    return int3{
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}
