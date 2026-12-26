struct float4
{
    float x, y, z, w;
};

static float4
operator+(float4 a, float4 b)
{
    return float4{
        a.x + b.x,
        a.y + b.y,
        a.z + b.z,
        a.w + b.w,
    };
}

static float4
operator-(float4 a, float4 b)
{
    return float4{
        a.x - b.x,
        a.y - b.y,
        a.z - b.z,
        a.w - b.w,
    };
}

static float4
operator-(float4 a)
{
    return float4{-a.x, -a.y, -a.z, -a.w};
}

static float4
operator*(float4 a, float s)
{
    return float4{
        a.x * s,
        a.y * s,
        a.z * s,
        a.w * s,
    };
}

static float4
operator*(float s, float4 a)
{
    return float4{
        a.x * s,
        a.y * s,
        a.z * s,
        a.w * s,
    };
}

static float4
operator/(float4 a, float s)
{
    return float4{
        a.x / s,
        a.y / s,
        a.z / s,
        a.w / s,
    };
}

static float4
operator*(float4 a, float4 b)
{
    return float4{a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w};
}

static float4
operator/(float4 a, float4 b)
{
    return float4{a.x / b.x, a.y / b.y, a.z / b.z, a.w / b.w};
}

static float4&
operator+=(float4& a, float4 b)
{
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;
    a.w += b.w;

    return a;
}

static float4&
operator-=(float4& a, float4 b)
{
    a.x -= b.x;
    a.y -= b.y;
    a.z -= b.z;
    a.w -= b.w;

    return a;
}

static float4&
operator*=(float4& a, float s)
{
    a.x *= s;
    a.y *= s;
    a.z *= s;
    a.w *= s;

    return a;
}

static float4&
operator/=(float4& a, float s)
{
    a.x /= s;
    a.y /= s;
    a.z /= s;
    a.w /= s;

    return a;
}

static float4
MinFv4(float4 a, float4 b)
{
    return float4{
        MinF32(a.x, b.x),
        MinF32(a.y, b.y),
        MinF32(a.z, b.z),
        MinF32(a.w, b.w),
    };
}

static float4
MaxFv4(float4 a, float4 b)
{
    return float4{
        MaxF32(a.x, b.x),
        MaxF32(a.y, b.y),
        MaxF32(a.z, b.z),
        MaxF32(a.w, b.w),
    };
}

static float4
AbsFv4(float4 a)
{
    return float4{AbsF32(a.x), AbsF32(a.y), AbsF32(a.z), AbsF32(a.w)};
}

static float4
ClampFv4(float4 a, float4 Lo, float4 Hi)
{
    return float4{
        ClampF32(a.x, Lo.x, Hi.x),
        ClampF32(a.y, Lo.y, Hi.y),
        ClampF32(a.z, Lo.z, Hi.z),
        ClampF32(a.w, Lo.w, Hi.w),
    };
}

static float4
MulAddFv4(float4 a, float s, float4 c)
{
    return float4{
        MulAdd32(a.x, s, c.x),
        MulAdd32(a.y, s, c.y),
        MulAdd32(a.z, s, c.z),
        MulAdd32(a.w, s, c.w),
    };
}

static float
DotFv4(float4 a, float4 b)
{
    return MulAdd32(a.x, b.x, MulAdd32(a.y, b.y, MulAdd32(a.z, b.z, a.w * b.w)));
}

static float
LenSqrFv4(float4 v)
{
    return DotFv4(v, v);
}

static float
LenFv4(float4 v)
{
    return Sqrt32(LenSqrFv4(v));
}

static float
DistanceFv4(float4 a, float4 b)
{
    return LenFv4(a - b);
}

static float4
NormFv4(float4 v)
{
    float Length = LenFv4(v);
    v.x = v.x / Length;
    v.y = v.y / Length;
    v.z = v.z / Length;
    v.w = v.w / Length;

    return v;
}

static float4
SafeNormFv4(float4 v)
{
    float Length = LenFv4(v);
    if (Length <= 0.0f)
        return float4{0.0f, 0.0f, 0.0f, 0.0f};

    v.x = v.x / Length;
    v.y = v.y / Length;
    v.z = v.z / Length;
    v.w = v.w / Length;

    return v;
}

static float4
LerpFv4(float4 a, float4 b, float t)
{
    return float4{
        MulAdd32(b.x - a.x, t, a.x),
        MulAdd32(b.y - a.y, t, a.y),
        MulAdd32(b.z - a.z, t, a.z),
        MulAdd32(b.w - a.w, t, a.w),
    };
}

static float4
ReflectFv4(float4 v, float4 n)
{
    return MulAddFv4(n, -2.0f * DotFv4(v, n), v);
}

static float4
ProjectFv4(float4 v, float4 Onto)
{
    float d = DotFv4(Onto, Onto);
    if (d == 0.0f)
        return float4{0.0f, 0.0f, 0.0f, 0.0f};

    return Onto * (DotFv4(v, Onto) / d);
}

static float4
RejectFv4(float4 v, float4 Onto)
{
    return v - ProjectFv4(v, Onto);
}
