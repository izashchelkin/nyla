struct double2
{
    double x, y;
};

static double2
operator+(double2 a, double2 b)
{
    return double2{a.x + b.x, a.y + b.y};
}

static double2
operator-(double2 a, double2 b)
{
    return double2{a.x - b.x, a.y - b.y};
}

static double2
operator-(double2 a)
{
    return double2{-a.x, -a.y};
}

static double2
operator*(double2 a, double s)
{
    return double2{a.x * s, a.y * s};
}

static double2
operator*(double s, double2 a)
{
    return double2{a.x * s, a.y * s};
}

static double2
operator/(double2 a, double s)
{
    return double2{a.x / s, a.y / s};
}

static double2
operator*(double2 a, double2 b)
{
    return double2{a.x * b.x, a.y * b.y};
}

static double2
operator/(double2 a, double2 b)
{
    return double2{a.x / b.x, a.y / b.y};
}

static double2&
operator+=(double2& a, double2 b)
{
    a.x += b.x;
    a.y += b.y;

    return a;
}

static double2&
operator-=(double2& a, double2 b)
{
    a.x -= b.x;
    a.y -= b.y;

    return a;
}

static double2&
operator*=(double2& a, double s)
{
    a.x *= s;
    a.y *= s;

    return a;
}

static double2&
operator/=(double2& a, double s)
{
    a.x /= s;
    a.y /= s;

    return a;
}

static double2
MinDv2(double2 a, double2 b)
{
    return double2{MinF64(a.x, b.x), MinF64(a.y, b.y)};
}

static double2
MaxDv2(double2 a, double2 b)
{
    return double2{MaxF64(a.x, b.x), MaxF64(a.y, b.y)};
}

static double2
AbsDv2(double2 a)
{
    return double2{AbsF64(a.x), AbsF64(a.y)};
}

static double2
ClampDv2(double2 a, double2 Lo, double2 Hi)
{
    return double2{ClampF64(a.x, Lo.x, Hi.x), ClampF64(a.y, Lo.y, Hi.y)};
}

static double2
MulAddDv2(double2 a, double s, double2 c)
{
    return double2{
        MulAdd64(a.x, s, c.x),
        MulAdd64(a.y, s, c.y),
    };
}

static double
DotDv2(double2 a, double2 b)
{
    return MulAdd64(a.x, b.x, a.y * b.y);
}

static double
LenSqrDv2(double2 v)
{
    return DotDv2(v, v);
}

static double
LenDv2(double2 v)
{
    return Sqrt64(LenSqrDv2(v));
}

static double
DistanceDv2(double2 a, double2 b)
{
    return LenDv2(a - b);
}

static double2
NormDv2(double2 v)
{
    double Length = LenDv2(v);
    v.x = v.x / Length;
    v.y = v.y / Length;

    return v;
}

static double2
SafeNormDv2(double2 v)
{
    double Length = LenDv2(v);
    if (Length <= 0.0)
        return double2{0.0, 0.0};

    v.x = v.x / Length;
    v.y = v.y / Length;

    return v;
}

static double2
LerpDv2(double2 a, double2 b, double t)
{
    return double2{
        MulAdd64(b.x - a.x, t, a.x),
        MulAdd64(b.y - a.y, t, a.y),
    };
}

static double2
ReflectDv2(double2 v, double2 n)
{
    return MulAddDv2(n, -2.0 * DotDv2(v, n), v);
}

static double2
ProjectDv2(double2 v, double2 Onto)
{
    double d = DotDv2(Onto, Onto);
    if (d == 0.0)
        return double2{0.0, 0.0};

    return Onto * (DotDv2(v, Onto) / d);
}

static double2
RejectDv2(double2 v, double2 Onto)
{
    return v - ProjectDv2(v, Onto);
}
