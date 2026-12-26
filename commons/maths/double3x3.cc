struct double3x3
{
    double3 Cols[3];
};

#define IDENTITY_3X3_D (double3x3{ \
    double3{1.0, 0.0, 0.0}, \
    double3{0.0, 1.0, 0.0}, \
    double3{0.0, 0.0, 1.0}, \
})

static double3
operator*(double3x3 m, double3 v)
{
    double3 ret = m.Cols[0] * v.x;
    ret = MulAddDv3(m.Cols[1], v.y, ret);
    ret = MulAddDv3(m.Cols[2], v.z, ret);

    return ret;
}

static double3x3
operator*(double3x3 a, double3x3 b)
{
    double3x3 ret{};

    for (uint64_t col = 0; col < 3; ++col)
        ret.Cols[col] = a * b.Cols[col];

    return ret;
}

static double3x3&
operator*=(double3x3& a, double3x3 b)
{
    a = a * b;

    return a;
}

static double3x3
TransposeD3x3(double3x3* m)
{
    double3x3 Ret{};

    for (uint64_t row = 0; row < 3; ++row) {
        for (uint64_t col = 0; col < 3; ++col)
            ((double*)&Ret.Cols[row])[col] = ((double*)&m->Cols[col])[row];
    }

    return Ret;
}

static double
DeterminantD3x3(double3x3* m)
{
    return DotDv3(m->Cols[0], CrossDv3(m->Cols[1], m->Cols[2]));
}

static double3x3
InverseD3x3(double3x3* m)
{
    double3 R0 = CrossDv3(m->Cols[1], m->Cols[2]);
    double3 R1 = CrossDv3(m->Cols[2], m->Cols[0]);
    double3 R2 = CrossDv3(m->Cols[0], m->Cols[1]);

    double Det = DotDv3(m->Cols[0], R0);
    DASSERT(Det != 0.0);

    double Inv = 1.0 / Det;

    return double3x3{
        double3{R0.x * Inv, R1.x * Inv, R2.x * Inv},
        double3{R0.y * Inv, R1.y * Inv, R2.y * Inv},
        double3{R0.z * Inv, R1.z * Inv, R2.z * Inv},
    };
}

static void
InvertD3x3(double3x3* m, double3x3* InvOut)
{
    *InvOut = InverseD3x3(m);
}

static double3x3
FromBasisD3x3(double3 x, double3 y, double3 z)
{
    return double3x3{
        x,
        y,
        z,
    };
}

static double3
BasisXD3x3(double3x3* m)
{
    return m->Cols[0];
}

static double3
BasisYD3x3(double3x3* m)
{
    return m->Cols[1];
}

static double3
BasisZD3x3(double3x3* m)
{
    return m->Cols[2];
}

static double3x3
OrthonormalizeD3x3(double3x3* m)
{
    double3 x = SafeNormDv3(m->Cols[0]);
    double3 y = SafeNormDv3(MulAddDv3(x, -DotDv3(x, m->Cols[1]), m->Cols[1]));
    double3 z = CrossDv3(x, y);

    return double3x3{x, y, z};
}

static double3
TransformVectorD3x3(double3x3* m, double3 v)
{
    return *m * v;
}

static double3
TransformNormalD3x3(double3x3* m, double3 n)
{
    double3x3 Inv = InverseD3x3(m);

    return TransposeD3x3(&Inv) * n;
}

static double3x3
ComposeD3x3(double3 Scale, double3x3* Rotation)
{
    double3x3 Ret = *Rotation;

    Ret.Cols[0] = Ret.Cols[0] * Scale.x;
    Ret.Cols[1] = Ret.Cols[1] * Scale.y;
    Ret.Cols[2] = Ret.Cols[2] * Scale.z;

    return Ret;
}

static void
DecomposeD3x3(double3x3* m, double3x3* Rotation, double3* Scale)
{
    Scale->x = LenDv3(m->Cols[0]);
    Scale->y = LenDv3(m->Cols[1]);
    Scale->z = LenDv3(m->Cols[2]);

    *Rotation = OrthonormalizeD3x3(m);
}
