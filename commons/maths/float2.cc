struct float2
{
    float x, y;
};

static float2
operator+(float2 a, float2 b)
{
    return float2{a.x + b.x, a.y + b.y};
}

static float2
operator-(float2 a, float2 b)
{
    return float2{a.x - b.x, a.y - b.y};
}

static float2
operator-(float2 a)
{
    return float2{-a.x, -a.y};
}

static float2
operator*(float2 a, float s)
{
    return float2{a.x * s, a.y * s};
}

static float2
operator*(float s, float2 a)
{
    return float2{a.x * s, a.y * s};
}

static float2
operator/(float2 a, float s)
{
    return float2{a.x / s, a.y / s};
}

static float2
operator*(float2 a, float2 b)
{
    return float2{a.x * b.x, a.y * b.y};
}

static float2
operator/(float2 a, float2 b)
{
    return float2{a.x / b.x, a.y / b.y};
}

static float2&
operator+=(float2& a, float2 b)
{
    a.x += b.x;
    a.y += b.y;

    return a;
}

static float2&
operator-=(float2& a, float2 b)
{
    a.x -= b.x;
    a.y -= b.y;

    return a;
}

static float2&
operator*=(float2& a, float s)
{
    a.x *= s;
    a.y *= s;

    return a;
}

static float2&
operator/=(float2& a, float s)
{
    a.x /= s;
    a.y /= s;

    return a;
}

static float2
MinFv2(float2 a, float2 b)
{
    return float2{MinF32(a.x, b.x), MinF32(a.y, b.y)};
}

static float2
MaxFv2(float2 a, float2 b)
{
    return float2{MaxF32(a.x, b.x), MaxF32(a.y, b.y)};
}

static float2
AbsFv2(float2 a)
{
    return float2{AbsF32(a.x), AbsF32(a.y)};
}

static float2
ClampFv2(float2 a, float2 Lo, float2 Hi)
{
    return float2{ClampF32(a.x, Lo.x, Hi.x), ClampF32(a.y, Lo.y, Hi.y)};
}

static float2
MulAddFv2(float2 a, float s, float2 c)
{
    return float2{
        MulAdd32(a.x, s, c.x),
        MulAdd32(a.y, s, c.y),
    };
}

static float
DotFv2(float2 a, float2 b)
{
    return MulAdd32(a.x, b.x, a.y * b.y);
}

static float
LenSqrFv2(float2 v)
{
    return DotFv2(v, v);
}

static float
LenFv2(float2 v)
{
    return Sqrt32(LenSqrFv2(v));
}

static float
DistanceFv2(float2 a, float2 b)
{
    return LenFv2(a - b);
}

static float2
NormFv2(float2 v)
{
    float Length = LenFv2(v);
    v.x = v.x / Length;
    v.y = v.y / Length;

    return v;
}

static float2
SafeNormFv2(float2 v)
{
    float Length = LenFv2(v);
    if (Length <= 0.0f)
        return float2{0.0f, 0.0f};

    v.x = v.x / Length;
    v.y = v.y / Length;

    return v;
}

static float2
LerpFv2(float2 a, float2 b, float t)
{
    return float2{
        MulAdd32(b.x - a.x, t, a.x),
        MulAdd32(b.y - a.y, t, a.y),
    };
}

static float2
ReflectFv2(float2 v, float2 n)
{
    return MulAddFv2(n, -2.0f * DotFv2(v, n), v);
}

static float2
ProjectFv2(float2 v, float2 Onto)
{
    float d = DotFv2(Onto, Onto);
    if (d == 0.0f)
        return float2{0.0f, 0.0f};

    return Onto * (DotFv2(v, Onto) / d);
}

static float2
RejectFv2(float2 v, float2 Onto)
{
    return v - ProjectFv2(v, Onto);
}
