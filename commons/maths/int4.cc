struct int4
{
    int32_t x, y, z, w;
};

static int4
operator+(int4 a, int4 b)
{
    return int4{a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w};
}

static int4
operator-(int4 a, int4 b)
{
    return int4{a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w};
}

static int4
operator-(int4 a)
{
    return int4{-a.x, -a.y, -a.z, -a.w};
}

static int4
operator*(int4 a, int32_t s)
{
    return int4{a.x * s, a.y * s, a.z * s, a.w * s};
}

static int4
operator*(int32_t s, int4 a)
{
    return int4{a.x * s, a.y * s, a.z * s, a.w * s};
}

static int4
operator/(int4 a, int32_t s)
{
    return int4{a.x / s, a.y / s, a.z / s, a.w / s};
}

static int4
operator*(int4 a, int4 b)
{
    return int4{a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w};
}

static int4
operator/(int4 a, int4 b)
{
    return int4{a.x / b.x, a.y / b.y, a.z / b.z, a.w / b.w};
}

static int4&
operator+=(int4& a, int4 b)
{
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;
    a.w += b.w;

    return a;
}

static int4&
operator-=(int4& a, int4 b)
{
    a.x -= b.x;
    a.y -= b.y;
    a.z -= b.z;
    a.w -= b.w;

    return a;
}

static int4&
operator*=(int4& a, int32_t s)
{
    a.x *= s;
    a.y *= s;
    a.z *= s;
    a.w *= s;

    return a;
}

static int4&
operator/=(int4& a, int32_t s)
{
    a.x /= s;
    a.y /= s;
    a.z /= s;
    a.w /= s;

    return a;
}

static int4
MinIv4(int4 a, int4 b)
{
    return int4{
        MinI32(a.x, b.x),
        MinI32(a.y, b.y),
        MinI32(a.z, b.z),
        MinI32(a.w, b.w),
    };
}

static int4
MaxIv4(int4 a, int4 b)
{
    return int4{
        MaxI32(a.x, b.x),
        MaxI32(a.y, b.y),
        MaxI32(a.z, b.z),
        MaxI32(a.w, b.w),
    };
}

static int4
AbsIv4(int4 a)
{
    return int4{AbsI32(a.x), AbsI32(a.y), AbsI32(a.z), AbsI32(a.w)};
}

static int4
ClampIv4(int4 a, int4 Lo, int4 Hi)
{
    return int4{
        ClampI32(a.x, Lo.x, Hi.x),
        ClampI32(a.y, Lo.y, Hi.y),
        ClampI32(a.z, Lo.z, Hi.z),
        ClampI32(a.w, Lo.w, Hi.w),
    };
}

static int32_t
DotIv4(int4 a, int4 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}
