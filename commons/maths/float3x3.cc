struct float3x3
{
    float3 Cols[3];
};

#define IDENTITY_3X3 (float3x3{ \
    float3{1.0f, 0.0f, 0.0f}, \
    float3{0.0f, 1.0f, 0.0f}, \
    float3{0.0f, 0.0f, 1.0f}, \
})

static float3
operator*(float3x3 m, float3 v)
{
    float3 ret = m.Cols[0] * v.x;
    ret = MulAddFv3(m.Cols[1], v.y, ret);
    ret = MulAddFv3(m.Cols[2], v.z, ret);

    return ret;
}

static float3x3
operator*(float3x3 a, float3x3 b)
{
    float3x3 ret{};

    for (uint64_t col = 0; col < 3; ++col)
        ret.Cols[col] = a * b.Cols[col];

    return ret;
}

static float3x3&
operator*=(float3x3& a, float3x3 b)
{
    a = a * b;

    return a;
}

static float3x3
TransposeF3x3(float3x3* m)
{
    float3x3 Ret{};

    for (uint64_t row = 0; row < 3; ++row) {
        for (uint64_t col = 0; col < 3; ++col)
            ((float*)&Ret.Cols[row])[col] = ((float*)&m->Cols[col])[row];
    }

    return Ret;
}

static float
DeterminantF3x3(float3x3* m)
{
    return DotFv3(m->Cols[0], CrossFv3(m->Cols[1], m->Cols[2]));
}

static float3x3
InverseF3x3(float3x3* m)
{
    float3 R0 = CrossFv3(m->Cols[1], m->Cols[2]);
    float3 R1 = CrossFv3(m->Cols[2], m->Cols[0]);
    float3 R2 = CrossFv3(m->Cols[0], m->Cols[1]);

    float Det = DotFv3(m->Cols[0], R0);
    DASSERT(Det != 0.0f);

    float Inv = 1.0f / Det;

    float3x3 Ret{
        float3{R0.x * Inv, R1.x * Inv, R2.x * Inv},
        float3{R0.y * Inv, R1.y * Inv, R2.y * Inv},
        float3{R0.z * Inv, R1.z * Inv, R2.z * Inv},
    };

    return Ret;
}

static void
InvertF3x3(float3x3* m, float3x3* InvOut)
{
    *InvOut = InverseF3x3(m);
}

static float3x3
FromBasisF3x3(float3 x, float3 y, float3 z)
{
    return float3x3{
        x,
        y,
        z,
    };
}

static float3
BasisXF3x3(float3x3* m)
{
    return m->Cols[0];
}

static float3
BasisYF3x3(float3x3* m)
{
    return m->Cols[1];
}

static float3
BasisZF3x3(float3x3* m)
{
    return m->Cols[2];
}

static float3x3
OrthonormalizeF3x3(float3x3* m)
{
    float3 x = SafeNormFv3(m->Cols[0]);
    float3 y = MulAddFv3(x, -DotFv3(x, m->Cols[1]), m->Cols[1]);
    y = SafeNormFv3(y);

    float3 z = CrossFv3(x, y);

    return float3x3{x, y, z};
}

static float3
TransformVectorF3x3(float3x3* m, float3 v)
{
    return *m * v;
}

static float3
TransformNormalF3x3(float3x3* m, float3 n)
{
    float3x3 Inv = InverseF3x3(m);

    return TransposeF3x3(&Inv) * n;
}

static float3x3
ComposeF3x3(float3 Scale, float3x3* Rotation)
{
    float3x3 Ret = *Rotation;

    Ret.Cols[0] = Ret.Cols[0] * Scale.x;
    Ret.Cols[1] = Ret.Cols[1] * Scale.y;
    Ret.Cols[2] = Ret.Cols[2] * Scale.z;

    return Ret;
}

static void
DecomposeF3x3(float3x3* m, float3x3* Rotation, float3* Scale)
{
    Scale->x = LenFv3(m->Cols[0]);
    Scale->y = LenFv3(m->Cols[1]);
    Scale->z = LenFv3(m->Cols[2]);

    *Rotation = OrthonormalizeF3x3(m);
}
