struct float4x4
{
    float4 Cols[4];
};

#define IDENTITY_4X4 (float4x4{ \
    float4{1, 0, 0, 0}, \
    float4{0, 1, 0, 0}, \
    float4{0, 0, 1, 0}, \
    float4{0, 0, 0, 1}, \
})

static float4
operator*(float4x4 m, float4 v)
{
    float4 ret = m.Cols[0] * v.x;
    ret = MulAddFv4(m.Cols[1], v.y, ret);
    ret = MulAddFv4(m.Cols[2], v.z, ret);
    ret = MulAddFv4(m.Cols[3], v.w, ret);

    return ret;
}

static float4x4
operator*(float4x4 a, float4x4 b)
{
    float4x4 ret{};

    for (uint64_t col = 0; col < 4; ++col)
        ret.Cols[col] = a * b.Cols[col];

    return ret;
}

static float4x4&
operator*=(float4x4& a, float4x4 b)
{
    a = a * b;

    return a;
}

static float4x4
TransposeF4x4(float4x4* m)
{
    float4x4 Ret{};

    for (uint64_t row = 0; row < 4; ++row) {
        for (uint64_t col = 0; col < 4; ++col)
            ((float*)&Ret.Cols[row])[col] = ((float*)&m->Cols[col])[row];
    }

    return Ret;
}

static float3x3
Minor3F4x4(float4x4* m, uint64_t Er, uint64_t Ec)
{
    float3x3 Ret{};
    uint64_t Oi = 0;

    for (uint64_t col = 0; col < 4; ++col) {
        if (col == Ec)
            continue;

        uint64_t Oj = 0;

        for (uint64_t row = 0; row < 4; ++row) {
            if (row == Er)
                continue;

            ((float*)&Ret.Cols[Oi])[Oj] = ((float*)&m->Cols[col])[row];
            ++Oj;
        }

        ++Oi;
    }

    return Ret;
}

static float
DeterminantF4x4(float4x4* m)
{
    float* e = (float*)m;

    float3x3 M0 = Minor3F4x4(m, 0, 0);
    float3x3 M1 = Minor3F4x4(m, 0, 1);
    float3x3 M2 = Minor3F4x4(m, 0, 2);
    float3x3 M3 = Minor3F4x4(m, 0, 3);

    float D0 = DeterminantF3x3(&M0);
    float D1 = DeterminantF3x3(&M1);
    float D2 = DeterminantF3x3(&M2);
    float D3 = DeterminantF3x3(&M3);

    return DiffOfProductsF32(e[0], D0, e[4], D1) + DiffOfProductsF32(e[8], D2, e[12], D3);
}

static void
InvertF4x4(float4x4* m, float4x4* InvOut)
{
    float a[4][8];

    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col)
            a[row][col] = ((float*)&m->Cols[col])[row];

        for (int col = 0; col < 4; ++col)
            a[row][col + 4] = row == col ? 1.0f : 0.0f;
    }

    for (int col = 0; col < 4; ++col) {
        int PivotRow = col;

        for (int row = col + 1; row < 4; ++row) {
            if (AbsF32(a[row][col]) > AbsF32(a[PivotRow][col]))
                PivotRow = row;
        }

        float PivotAbs = AbsF32(a[PivotRow][col]);
        DASSERT(PivotAbs > 1e-8f);

        if (PivotRow != col) {
            for (int i = 0; i < 8; ++i) {
                float Temp = a[col][i];
                a[col][i] = a[PivotRow][i];
                a[PivotRow][i] = Temp;
            }
        }

        float Pivot = a[col][col];

        for (int i = 0; i < 8; ++i)
            a[col][i] /= Pivot;

        for (int row = 0; row < 4; ++row) {
            if (row == col)
                continue;

            float Factor = a[row][col];

            for (int i = 0; i < 8; ++i)
                a[row][i] = MulAdd32(-Factor, a[col][i], a[row][i]);
        }
    }

    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col)
            ((float*)&InvOut->Cols[col])[row] = a[row][col + 4];
    }
}

static float4x4
InverseF4x4(float4x4* m)
{
    float4x4 Ret{};
    InvertF4x4(m, &Ret);

    return Ret;
}

static float4x4
TranslateTransform(float4 v)
{
    float4x4 Ret = IDENTITY_4X4;

    for (uint64_t i = 0; i < 4; ++i)
        ((float*)&Ret.Cols[3])[i] = ((float*)&v)[i];

    return Ret;
}

static float4x4
ScaleTransform(float4 v)
{
    float4x4 Ret = IDENTITY_4X4;

    for (uint32_t i = 0; i < 4; ++i)
        ((float*)&Ret.Cols[i])[i] = ((float*)&v)[i];

    return Ret;
}

static float4x4
RotateTransform(float Radians)
{
    float4x4 Ret = IDENTITY_4X4;

    float c = cosf(Radians);
    float s = sinf(Radians);

    ((float*)&Ret.Cols[0])[0] = c;
    ((float*)&Ret.Cols[0])[1] = s;
    ((float*)&Ret.Cols[1])[0] = -s;
    ((float*)&Ret.Cols[1])[1] = c;

    return Ret;
}

static float4x4
OrthoProjection(float Left, float Right, float Top, float Bottom, float NearPlane, float FarPlane)
{
    float Two = 2.f;
    float RightMinusLeft = (Right - Left);
    float TopMinusBottom = (Top - Bottom);
    float FarMinusNear = (FarPlane - NearPlane);

    return float4x4{
        float4{Two / RightMinusLeft, 0.f, 0.f, 0.f}, float4{0.f, Two / TopMinusBottom, 0.f, 0.f},
        float4{0.f, 0.f, 1.f / FarMinusNear, 0.f},
        float4{-(Right + Left) / RightMinusLeft, -(Top + Bottom) / TopMinusBottom, -NearPlane / FarMinusNear, 1.f}};
}

static float4x4
PerspectiveProjection(float FovRadians, float Aspect, float NearPlane, float FarPlane)
{
    float HalfFov = FovRadians * .5f;
    float f = 1.f / tanf(HalfFov);
    float FarMinusNear = FarPlane - NearPlane;

    return float4x4{
        f / Aspect,
        0.f,
        0.f,
        0.f,
        0.f,
        f,
        0.f,
        0.f,
        0.f,
        0.f,
        FarPlane / FarMinusNear,
        1.f,
        0.f,
        0.f,
        -(FarPlane * NearPlane) / FarMinusNear,
        0.f,
    };
}

static float4x4
LookAtView(float3 Eye, float3 Center, float3 Up)
{
    float3 f = NormFv3(Center - Eye);
    float3 s = NormFv3(CrossFv3(f, Up));
    float3 u = CrossFv3(s, f);

    return float4x4{
        s.x,
        u.x,
        f.x,
        0.f,

        s.y,
        u.y,
        f.y,
        0.f,

        s.z,
        u.z,
        f.z,
        0.f,

        -(DotFv3(s, Eye)),
        -(DotFv3(u, Eye)),
        -(DotFv3(f, Eye)),
        1.f,
    };
}

static float3
BasisXF4x4(float4x4* m)
{
    return float3{m->Cols[0].x, m->Cols[0].y, m->Cols[0].z};
}

static float3
BasisYF4x4(float4x4* m)
{
    return float3{m->Cols[1].x, m->Cols[1].y, m->Cols[1].z};
}

static float3
BasisZF4x4(float4x4* m)
{
    return float3{m->Cols[2].x, m->Cols[2].y, m->Cols[2].z};
}

static float3
TranslationF4x4(float4x4* m)
{
    return float3{m->Cols[3].x, m->Cols[3].y, m->Cols[3].z};
}

static float3x3
RotationPartF4x4(float4x4* m)
{
    return float3x3{
        BasisXF4x4(m),
        BasisYF4x4(m),
        BasisZF4x4(m),
    };
}

static float4x4
OrthonormalizeF4x4(float4x4* m)
{
    float3x3 Part = RotationPartF4x4(m);
    float3x3 Rot = OrthonormalizeF3x3(&Part);
    float3 t = TranslationF4x4(m);

    return float4x4{
        float4{Rot.Cols[0].x, Rot.Cols[0].y, Rot.Cols[0].z, 0.0f},
        float4{Rot.Cols[1].x, Rot.Cols[1].y, Rot.Cols[1].z, 0.0f},
        float4{Rot.Cols[2].x, Rot.Cols[2].y, Rot.Cols[2].z, 0.0f},
        float4{t.x, t.y, t.z, 1.0f},
    };
}

static float4x4
ComposeF4x4(float3 Translation, float3x3* Rotation, float3 Scale)
{
    return float4x4{
        float4{Rotation->Cols[0].x * Scale.x, Rotation->Cols[0].y * Scale.x, Rotation->Cols[0].z * Scale.x, 0.0f},
        float4{Rotation->Cols[1].x * Scale.y, Rotation->Cols[1].y * Scale.y, Rotation->Cols[1].z * Scale.y, 0.0f},
        float4{Rotation->Cols[2].x * Scale.z, Rotation->Cols[2].y * Scale.z, Rotation->Cols[2].z * Scale.z, 0.0f},
        float4{Translation.x, Translation.y, Translation.z, 1.0f},
    };
}

static void
DecomposeF4x4(float4x4* m, float3* Offset, float3x3* Rotation, float3* Scale)
{
    float3x3 Part = RotationPartF4x4(m);

    *Offset = TranslationF4x4(m);
    DecomposeF3x3(&Part, Rotation, Scale);
}

static float3
TransformPointF4x4(float4x4* m, float3 p)
{
    float4 r = (*m) * float4{p.x, p.y, p.z, 1.0f};
    if (r.w != 0.0f && r.w != 1.0f) {
        r.x = r.x / r.w;
        r.y = r.y / r.w;
        r.z = r.z / r.w;
    }

    return float3{r.x, r.y, r.z};
}

static float3
TransformDirectionF4x4(float4x4* m, float3 v)
{
    float4 r = (*m) * float4{v.x, v.y, v.z, 0.0f};

    return float3{r.x, r.y, r.z};
}

static float3
TransformNormalF4x4(float4x4* m, float3 n)
{
    float4x4 Inv = InverseF4x4(m);
    float4x4 InvT = TransposeF4x4(&Inv);

    return TransformDirectionF4x4(&InvT, n);
}
