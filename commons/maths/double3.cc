struct double3
{
    double x, y, z;
};

static double3
operator+(double3 a, double3 b)
{
    return double3{a.x + b.x, a.y + b.y, a.z + b.z};
}

static double3
operator-(double3 a, double3 b)
{
    return double3{a.x - b.x, a.y - b.y, a.z - b.z};
}

static double3
operator-(double3 a)
{
    return double3{-a.x, -a.y, -a.z};
}

static double3
operator*(double3 a, double s)
{
    return double3{a.x * s, a.y * s, a.z * s};
}

static double3
operator*(double s, double3 a)
{
    return double3{a.x * s, a.y * s, a.z * s};
}

static double3
operator/(double3 a, double s)
{
    return double3{a.x / s, a.y / s, a.z / s};
}

static double3
operator*(double3 a, double3 b)
{
    return double3{a.x * b.x, a.y * b.y, a.z * b.z};
}

static double3
operator/(double3 a, double3 b)
{
    return double3{a.x / b.x, a.y / b.y, a.z / b.z};
}

static double3&
operator+=(double3& a, double3 b)
{
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;

    return a;
}

static double3&
operator-=(double3& a, double3 b)
{
    a.x -= b.x;
    a.y -= b.y;
    a.z -= b.z;

    return a;
}

static double3&
operator*=(double3& a, double s)
{
    a.x *= s;
    a.y *= s;
    a.z *= s;

    return a;
}

static double3&
operator/=(double3& a, double s)
{
    a.x /= s;
    a.y /= s;
    a.z /= s;

    return a;
}

static double3
MinDv3(double3 a, double3 b)
{
    return double3{MinF64(a.x, b.x), MinF64(a.y, b.y), MinF64(a.z, b.z)};
}

static double3
MaxDv3(double3 a, double3 b)
{
    return double3{MaxF64(a.x, b.x), MaxF64(a.y, b.y), MaxF64(a.z, b.z)};
}

static double3
AbsDv3(double3 a)
{
    return double3{AbsF64(a.x), AbsF64(a.y), AbsF64(a.z)};
}

static double3
ClampDv3(double3 a, double3 Lo, double3 Hi)
{
    return double3{
        ClampF64(a.x, Lo.x, Hi.x),
        ClampF64(a.y, Lo.y, Hi.y),
        ClampF64(a.z, Lo.z, Hi.z),
    };
}

static double3
MulAddDv3(double3 a, double s, double3 c)
{
    return double3{
        MulAdd64(a.x, s, c.x),
        MulAdd64(a.y, s, c.y),
        MulAdd64(a.z, s, c.z),
    };
}

static double
DotDv3(double3 a, double3 b)
{
    return MulAdd64(a.x, b.x, MulAdd64(a.y, b.y, a.z * b.z));
}

static double3
CrossDv3(double3 a, double3 b)
{
    return double3{
        DiffOfProductsF64(a.y, b.z, a.z, b.y),
        DiffOfProductsF64(a.z, b.x, a.x, b.z),
        DiffOfProductsF64(a.x, b.y, a.y, b.x),
    };
}

static double
LenSqrDv3(double3 v)
{
    return DotDv3(v, v);
}

static double
LenDv3(double3 v)
{
    return Sqrt64(LenSqrDv3(v));
}

static double
DistanceDv3(double3 a, double3 b)
{
    return LenDv3(a - b);
}

static double3
NormDv3(double3 v)
{
    double Length = LenDv3(v);
    v.x = v.x / Length;
    v.y = v.y / Length;
    v.z = v.z / Length;

    return v;
}

static double3
SafeNormDv3(double3 v)
{
    double Length = LenDv3(v);
    if (Length <= 0.0)
        return double3{0.0, 0.0, 0.0};

    v.x = v.x / Length;
    v.y = v.y / Length;
    v.z = v.z / Length;

    return v;
}

static double3
LerpDv3(double3 a, double3 b, double t)
{
    return double3{
        MulAdd64(b.x - a.x, t, a.x),
        MulAdd64(b.y - a.y, t, a.y),
        MulAdd64(b.z - a.z, t, a.z),
    };
}

static double3
ReflectDv3(double3 v, double3 n)
{
    return MulAddDv3(n, -2.0 * DotDv3(v, n), v);
}

static double3
ProjectDv3(double3 v, double3 Onto)
{
    double d = DotDv3(Onto, Onto);
    if (d == 0.0)
        return double3{0.0, 0.0, 0.0};

    return Onto * (DotDv3(v, Onto) / d);
}

static double3
RejectDv3(double3 v, double3 Onto)
{
    return v - ProjectDv3(v, Onto);
}
