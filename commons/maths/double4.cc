struct double4
{
    double x, y, z, w;
};

static double4
operator+(double4 a, double4 b)
{
    return double4{a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w};
}

static double4
operator-(double4 a, double4 b)
{
    return double4{a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w};
}

static double4
operator-(double4 a)
{
    return double4{-a.x, -a.y, -a.z, -a.w};
}

static double4
operator*(double4 a, double s)
{
    return double4{a.x * s, a.y * s, a.z * s, a.w * s};
}

static double4
operator*(double s, double4 a)
{
    return double4{a.x * s, a.y * s, a.z * s, a.w * s};
}

static double4
operator/(double4 a, double s)
{
    return double4{a.x / s, a.y / s, a.z / s, a.w / s};
}

static double4
operator*(double4 a, double4 b)
{
    return double4{a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w};
}

static double4
operator/(double4 a, double4 b)
{
    return double4{a.x / b.x, a.y / b.y, a.z / b.z, a.w / b.w};
}

static double4&
operator+=(double4& a, double4 b)
{
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;
    a.w += b.w;

    return a;
}

static double4&
operator-=(double4& a, double4 b)
{
    a.x -= b.x;
    a.y -= b.y;
    a.z -= b.z;
    a.w -= b.w;

    return a;
}

static double4&
operator*=(double4& a, double s)
{
    a.x *= s;
    a.y *= s;
    a.z *= s;
    a.w *= s;

    return a;
}

static double4&
operator/=(double4& a, double s)
{
    a.x /= s;
    a.y /= s;
    a.z /= s;
    a.w /= s;

    return a;
}

static double4
MinDv4(double4 a, double4 b)
{
    return double4{
        MinF64(a.x, b.x),
        MinF64(a.y, b.y),
        MinF64(a.z, b.z),
        MinF64(a.w, b.w),
    };
}

static double4
MaxDv4(double4 a, double4 b)
{
    return double4{
        MaxF64(a.x, b.x),
        MaxF64(a.y, b.y),
        MaxF64(a.z, b.z),
        MaxF64(a.w, b.w),
    };
}

static double4
AbsDv4(double4 a)
{
    return double4{AbsF64(a.x), AbsF64(a.y), AbsF64(a.z), AbsF64(a.w)};
}

static double4
ClampDv4(double4 a, double4 Lo, double4 Hi)
{
    return double4{
        ClampF64(a.x, Lo.x, Hi.x),
        ClampF64(a.y, Lo.y, Hi.y),
        ClampF64(a.z, Lo.z, Hi.z),
        ClampF64(a.w, Lo.w, Hi.w),
    };
}

static double4
MulAddDv4(double4 a, double s, double4 c)
{
    return double4{
        MulAdd64(a.x, s, c.x),
        MulAdd64(a.y, s, c.y),
        MulAdd64(a.z, s, c.z),
        MulAdd64(a.w, s, c.w),
    };
}

static double
DotDv4(double4 a, double4 b)
{
    return MulAdd64(a.x, b.x, MulAdd64(a.y, b.y, MulAdd64(a.z, b.z, a.w * b.w)));
}

static double
LenSqrDv4(double4 v)
{
    return DotDv4(v, v);
}

static double
LenDv4(double4 v)
{
    return Sqrt64(LenSqrDv4(v));
}

static double
DistanceDv4(double4 a, double4 b)
{
    return LenDv4(a - b);
}

static double4
NormDv4(double4 v)
{
    double Length = LenDv4(v);
    v.x = v.x / Length;
    v.y = v.y / Length;
    v.z = v.z / Length;
    v.w = v.w / Length;

    return v;
}

static double4
SafeNormDv4(double4 v)
{
    double Length = LenDv4(v);
    if (Length <= 0.0)
        return double4{0.0, 0.0, 0.0, 0.0};

    v.x = v.x / Length;
    v.y = v.y / Length;
    v.z = v.z / Length;
    v.w = v.w / Length;

    return v;
}

static double4
LerpDv4(double4 a, double4 b, double t)
{
    return double4{
        MulAdd64(b.x - a.x, t, a.x),
        MulAdd64(b.y - a.y, t, a.y),
        MulAdd64(b.z - a.z, t, a.z),
        MulAdd64(b.w - a.w, t, a.w),
    };
}

static double4
ReflectDv4(double4 v, double4 n)
{
    return MulAddDv4(n, -2.0 * DotDv4(v, n), v);
}

static double4
ProjectDv4(double4 v, double4 Onto)
{
    double d = DotDv4(Onto, Onto);
    if (d == 0.0)
        return double4{0.0, 0.0, 0.0, 0.0};

    return Onto * (DotDv4(v, Onto) / d);
}

static double4
RejectDv4(double4 v, double4 Onto)
{
    return v - ProjectDv4(v, Onto);
}
