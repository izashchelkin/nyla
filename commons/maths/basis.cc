struct basis
{
    float3 Right;
    float3 Up;
    float3 Forward;
};

static basis
BasisFromForwardUp(float3 Forward, float3 Up)
{
    float3 f = SafeNormFv3(Forward);
    if (LenSqrFv3(f) <= 0.0f)
        f = float3{0.0f, 0.0f, 1.0f};

    float3 r = CrossFv3(f, Up);
    if (LenSqrFv3(r) <= 1e-12f) {
        float3 Fallback = AbsF32(f.z) < 0.9f ? float3{0.0f, 0.0f, 1.0f} : float3{1.0f, 0.0f, 0.0f};
        r = CrossFv3(f, Fallback);
    }

    r = NormFv3(r);

    return basis{r, CrossFv3(r, f), f};
}

static basis
BasisFromDirection(float3 Forward)
{
    float3 f = SafeNormFv3(Forward);
    if (LenSqrFv3(f) <= 0.0f)
        f = float3{0.0f, 0.0f, 1.0f};

    float3 a = AbsFv3(f);
    float3 Reference = a.x <= a.y && a.x <= a.z ? float3{1.0f, 0.0f, 0.0f}
                                                : (a.y <= a.z ? float3{0.0f, 1.0f, 0.0f} : float3{0.0f, 0.0f, 1.0f});

    float3 r = NormFv3(CrossFv3(Reference, f));

    return basis{r, CrossFv3(f, r), f};
}

static basis
OrthonormalizeBasis(basis b)
{
    float3 f = SafeNormFv3(b.Forward);
    float3 r = SafeNormFv3(MulAddFv3(f, -DotFv3(f, b.Right), b.Right));

    return basis{r, CrossFv3(f, r), f};
}

static float3x3
BasisToMatrix(basis b)
{
    return float3x3{b.Right, b.Up, b.Forward};
}

static basis
BasisFromMatrix(float3x3* m)
{
    return basis{BasisXF3x3(m), BasisYF3x3(m), BasisZF3x3(m)};
}

static float3
RotateAboutAxis(float3 v, float3 Axis, float Radians)
{
    float3 a = SafeNormFv3(Axis);
    float c = cosf(Radians);
    float s = sinf(Radians);

    return MulAddFv3(v, c, MulAddFv3(CrossFv3(a, v), s, a * (DotFv3(a, v) * (1.0f - c))));
}
