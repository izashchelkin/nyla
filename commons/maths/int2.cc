struct int2
{
    int32_t x, y;
};

static int2
operator+(int2 a, int2 b)
{
    return int2{a.x + b.x, a.y + b.y};
}

static int2
operator-(int2 a, int2 b)
{
    return int2{a.x - b.x, a.y - b.y};
}

static int2
operator-(int2 a)
{
    return int2{-a.x, -a.y};
}

static int2
operator*(int2 a, int32_t s)
{
    return int2{a.x * s, a.y * s};
}

static int2
operator*(int32_t s, int2 a)
{
    return int2{a.x * s, a.y * s};
}

static int2
operator/(int2 a, int32_t s)
{
    return int2{a.x / s, a.y / s};
}

static int2
operator*(int2 a, int2 b)
{
    return int2{a.x * b.x, a.y * b.y};
}

static int2
operator/(int2 a, int2 b)
{
    return int2{a.x / b.x, a.y / b.y};
}

static int2&
operator+=(int2& a, int2 b)
{
    a.x += b.x;
    a.y += b.y;

    return a;
}

static int2&
operator-=(int2& a, int2 b)
{
    a.x -= b.x;
    a.y -= b.y;

    return a;
}

static int2&
operator*=(int2& a, int32_t s)
{
    a.x *= s;
    a.y *= s;

    return a;
}

static int2&
operator/=(int2& a, int32_t s)
{
    a.x /= s;
    a.y /= s;

    return a;
}

static int2
MinIv2(int2 a, int2 b)
{
    return int2{MinI32(a.x, b.x), MinI32(a.y, b.y)};
}

static int2
MaxIv2(int2 a, int2 b)
{
    return int2{MaxI32(a.x, b.x), MaxI32(a.y, b.y)};
}

static int2
AbsIv2(int2 a)
{
    return int2{AbsI32(a.x), AbsI32(a.y)};
}

static int2
ClampIv2(int2 a, int2 Lo, int2 Hi)
{
    return int2{ClampI32(a.x, Lo.x, Hi.x), ClampI32(a.y, Lo.y, Hi.y)};
}

static int32_t
DotIv2(int2 a, int2 b)
{
    return a.x * b.x + a.y * b.y;
}
