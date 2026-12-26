struct double4x4
{
    double4 Cols[4];
};

#define IDENTITY_4X4_D (double4x4{ \
    double4{1, 0, 0, 0}, \
    double4{0, 1, 0, 0}, \
    double4{0, 0, 1, 0}, \
    double4{0, 0, 0, 1}, \
})

static double4
operator*(double4x4 m, double4 v)
{
    double4 ret = m.Cols[0] * v.x;
    ret = MulAddDv4(m.Cols[1], v.y, ret);
    ret = MulAddDv4(m.Cols[2], v.z, ret);
    ret = MulAddDv4(m.Cols[3], v.w, ret);

    return ret;
}

static double4x4
operator*(double4x4 a, double4x4 b)
{
    double4x4 ret{};

    for (uint64_t col = 0; col < 4; ++col)
        ret.Cols[col] = a * b.Cols[col];

    return ret;
}

static double4x4&
operator*=(double4x4& a, double4x4 b)
{
    a = a * b;

    return a;
}

static double4x4
TransposeD4x4(double4x4* m)
{
    double4x4 Ret{};

    for (uint64_t row = 0; row < 4; ++row) {
        for (uint64_t col = 0; col < 4; ++col)
            ((double*)&Ret.Cols[row])[col] = ((double*)&m->Cols[col])[row];
    }

    return Ret;
}

static double3x3
Minor3D4x4(double4x4* m, uint64_t Er, uint64_t Ec)
{
    double3x3 Ret{};
    uint64_t Oi = 0;

    for (uint64_t col = 0; col < 4; ++col) {
        if (col == Ec)
            continue;

        uint64_t Oj = 0;

        for (uint64_t row = 0; row < 4; ++row) {
            if (row == Er)
                continue;

            ((double*)&Ret.Cols[Oi])[Oj] = ((double*)&m->Cols[col])[row];
            ++Oj;
        }

        ++Oi;
    }

    return Ret;
}

static double
DeterminantD4x4(double4x4* m)
{
    double* e = (double*)m;

    double3x3 M0 = Minor3D4x4(m, 0, 0);
    double3x3 M1 = Minor3D4x4(m, 0, 1);
    double3x3 M2 = Minor3D4x4(m, 0, 2);
    double3x3 M3 = Minor3D4x4(m, 0, 3);

    double D0 = DeterminantD3x3(&M0);
    double D1 = DeterminantD3x3(&M1);
    double D2 = DeterminantD3x3(&M2);
    double D3 = DeterminantD3x3(&M3);

    return DiffOfProductsF64(e[0], D0, e[4], D1) + DiffOfProductsF64(e[8], D2, e[12], D3);
}

static void
InvertD4x4(double4x4* m, double4x4* InvOut)
{
    double a[4][8];

    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col)
            a[row][col] = ((double*)&m->Cols[col])[row];

        for (int col = 0; col < 4; ++col)
            a[row][col + 4] = row == col ? 1.0 : 0.0;
    }

    for (int col = 0; col < 4; ++col) {
        int PivotRow = col;

        for (int row = col + 1; row < 4; ++row) {
            if (AbsF64(a[row][col]) > AbsF64(a[PivotRow][col]))
                PivotRow = row;
        }

        double PivotAbs = AbsF64(a[PivotRow][col]);
        DASSERT(PivotAbs > 1e-12);

        if (PivotRow != col) {
            for (int i = 0; i < 8; ++i) {
                double Temp = a[col][i];
                a[col][i] = a[PivotRow][i];
                a[PivotRow][i] = Temp;
            }
        }

        double Pivot = a[col][col];

        for (int i = 0; i < 8; ++i)
            a[col][i] /= Pivot;

        for (int row = 0; row < 4; ++row) {
            if (row == col)
                continue;

            double Factor = a[row][col];

            for (int i = 0; i < 8; ++i)
                a[row][i] = MulAdd64(-Factor, a[col][i], a[row][i]);
        }
    }

    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col)
            ((double*)&InvOut->Cols[col])[row] = a[row][col + 4];
    }
}

static double4x4
InverseD4x4(double4x4* m)
{
    double4x4 Ret{};
    InvertD4x4(m, &Ret);

    return Ret;
}

static double3
BasisXD4x4(double4x4* m)
{
    return double3{m->Cols[0].x, m->Cols[0].y, m->Cols[0].z};
}

static double3
BasisYD4x4(double4x4* m)
{
    return double3{m->Cols[1].x, m->Cols[1].y, m->Cols[1].z};
}

static double3
BasisZD4x4(double4x4* m)
{
    return double3{m->Cols[2].x, m->Cols[2].y, m->Cols[2].z};
}

static double3
TranslationD4x4(double4x4* m)
{
    return double3{m->Cols[3].x, m->Cols[3].y, m->Cols[3].z};
}

static double3x3
RotationPartD4x4(double4x4* m)
{
    return double3x3{
        BasisXD4x4(m),
        BasisYD4x4(m),
        BasisZD4x4(m),
    };
}

static double4x4
OrthonormalizeD4x4(double4x4* m)
{
    double3x3 Part = RotationPartD4x4(m);
    double3x3 Rot = OrthonormalizeD3x3(&Part);
    double3 t = TranslationD4x4(m);

    return double4x4{
        double4{Rot.Cols[0].x, Rot.Cols[0].y, Rot.Cols[0].z, 0.0},
        double4{Rot.Cols[1].x, Rot.Cols[1].y, Rot.Cols[1].z, 0.0},
        double4{Rot.Cols[2].x, Rot.Cols[2].y, Rot.Cols[2].z, 0.0},
        double4{t.x, t.y, t.z, 1.0},
    };
}

static double4x4
ComposeD4x4(double3 Translation, double3x3* Rotation, double3 Scale)
{
    return double4x4{
        double4{Rotation->Cols[0].x * Scale.x, Rotation->Cols[0].y * Scale.x, Rotation->Cols[0].z * Scale.x, 0.0},
        double4{Rotation->Cols[1].x * Scale.y, Rotation->Cols[1].y * Scale.y, Rotation->Cols[1].z * Scale.y, 0.0},
        double4{Rotation->Cols[2].x * Scale.z, Rotation->Cols[2].y * Scale.z, Rotation->Cols[2].z * Scale.z, 0.0},
        double4{Translation.x, Translation.y, Translation.z, 1.0},
    };
}

static void
DecomposeD4x4(double4x4* m, double3* Offset, double3x3* Rotation, double3* Scale)
{
    double3x3 Part = RotationPartD4x4(m);

    *Offset = TranslationD4x4(m);
    DecomposeD3x3(&Part, Rotation, Scale);
}

static double3
TransformPointD4x4(double4x4* m, double3 p)
{
    double4 r = (*m) * double4{p.x, p.y, p.z, 1.0};
    if (r.w != 0.0 && r.w != 1.0) {
        r.x = r.x / r.w;
        r.y = r.y / r.w;
        r.z = r.z / r.w;
    }

    return double3{r.x, r.y, r.z};
}

static double3
TransformDirectionD4x4(double4x4* m, double3 v)
{
    double4 r = (*m) * double4{v.x, v.y, v.z, 0.0};

    return double3{r.x, r.y, r.z};
}

static double3
TransformNormalD4x4(double4x4* m, double3 n)
{
    double4x4 Inv = InverseD4x4(m);
    double4x4 InvT = TransposeD4x4(&Inv);

    return TransformDirectionD4x4(&InvT, n);
}
