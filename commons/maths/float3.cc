struct float3
{
    float x, y, z;
};

static float3
operator+(float3 a, float3 b)
{
    return float3{
        a.x + b.x,
        a.y + b.y,
        a.z + b.z,
    };
}

static float3
operator-(float3 a, float3 b)
{
    return float3{
        a.x - b.x,
        a.y - b.y,
        a.z - b.z,
    };
}

static float3
operator-(float3 a)
{
    return float3{-a.x, -a.y, -a.z};
}

static float3
operator*(float3 a, float s)
{
    return float3{
        a.x * s,
        a.y * s,
        a.z * s,
    };
}

static float3
operator*(float s, float3 a)
{
    return float3{
        a.x * s,
        a.y * s,
        a.z * s,
    };
}

static float3
operator/(float3 a, float s)
{
    return float3{
        a.x / s,
        a.y / s,
        a.z / s,
    };
}

static float3
operator*(float3 a, float3 b)
{
    return float3{a.x * b.x, a.y * b.y, a.z * b.z};
}

static float3
operator/(float3 a, float3 b)
{
    return float3{a.x / b.x, a.y / b.y, a.z / b.z};
}

static float3&
operator+=(float3& a, float3 b)
{
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;

    return a;
}

static float3&
operator-=(float3& a, float3 b)
{
    a.x -= b.x;
    a.y -= b.y;
    a.z -= b.z;

    return a;
}

static float3&
operator*=(float3& a, float s)
{
    a.x *= s;
    a.y *= s;
    a.z *= s;

    return a;
}

static float3&
operator/=(float3& a, float s)
{
    a.x /= s;
    a.y /= s;
    a.z /= s;

    return a;
}

static float3
MinFv3(float3 a, float3 b)
{
    return float3{MinF32(a.x, b.x), MinF32(a.y, b.y), MinF32(a.z, b.z)};
}

static float3
MaxFv3(float3 a, float3 b)
{
    return float3{MaxF32(a.x, b.x), MaxF32(a.y, b.y), MaxF32(a.z, b.z)};
}

static float3
AbsFv3(float3 a)
{
    return float3{AbsF32(a.x), AbsF32(a.y), AbsF32(a.z)};
}

static float3
ClampFv3(float3 a, float3 Lo, float3 Hi)
{
    return float3{
        ClampF32(a.x, Lo.x, Hi.x),
        ClampF32(a.y, Lo.y, Hi.y),
        ClampF32(a.z, Lo.z, Hi.z),
    };
}

static float3
MulAddFv3(float3 a, float s, float3 c)
{
    return float3{
        MulAdd32(a.x, s, c.x),
        MulAdd32(a.y, s, c.y),
        MulAdd32(a.z, s, c.z),
    };
}

static float
DotFv3(float3 a, float3 b)
{
    return MulAdd32(a.x, b.x, MulAdd32(a.y, b.y, a.z * b.z));
}

static float3
CrossFv3(float3 a, float3 b)
{
    return float3{
        DiffOfProductsF32(a.y, b.z, a.z, b.y),
        DiffOfProductsF32(a.z, b.x, a.x, b.z),
        DiffOfProductsF32(a.x, b.y, a.y, b.x),
    };
}

static float
LenSqrFv3(float3 v)
{
    return DotFv3(v, v);
}

static float
LenFv3(float3 v)
{
    return Sqrt32(LenSqrFv3(v));
}

static float
DistanceFv3(float3 a, float3 b)
{
    return LenFv3(a - b);
}

static float3
NormFv3(float3 v)
{
    float Length = LenFv3(v);
    v.x = v.x / Length;
    v.y = v.y / Length;
    v.z = v.z / Length;

    return v;
}

static float3
SafeNormFv3(float3 v)
{
    float Length = LenFv3(v);
    if (Length <= 0.0f)
        return float3{0.0f, 0.0f, 0.0f};

    v.x = v.x / Length;
    v.y = v.y / Length;
    v.z = v.z / Length;

    return v;
}

static float3
LerpFv3(float3 a, float3 b, float t)
{
    return float3{
        MulAdd32(b.x - a.x, t, a.x),
        MulAdd32(b.y - a.y, t, a.y),
        MulAdd32(b.z - a.z, t, a.z),
    };
}

static float3
ReflectFv3(float3 v, float3 n)
{
    return MulAddFv3(n, -2.0f * DotFv3(v, n), v);
}

static float3
ProjectFv3(float3 v, float3 Onto)
{
    float d = DotFv3(Onto, Onto);
    if (d == 0.0f)
        return float3{0.0f, 0.0f, 0.0f};

    return Onto * (DotFv3(v, Onto) / d);
}

static float3
RejectFv3(float3 v, float3 Onto)
{
    return v - ProjectFv3(v, Onto);
}
