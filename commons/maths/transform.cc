struct transform
{
    float3 Position;
    quat   Rotation;
    float3 Scale;
};

static transform
TransformIdentity()
{
    return transform{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f}};
}

static float4x4
TransformToMatrix(transform* t)
{
    float3x3 Rotation = QuatToMatrix3(t->Rotation);

    return ComposeF4x4(t->Position, &Rotation, t->Scale);
}

static transform
TransformFromMatrixF4x4(float4x4* m)
{
    transform t;

    float3x3 Rotation;
    DecomposeF4x4(m, &t.Position, &Rotation, &t.Scale);
    t.Rotation = QuatFromMatrix3(&Rotation);

    return t;
}

static transform
operator*(transform parent, transform child)
{
    DASSERT(parent.Scale.x == parent.Scale.y && parent.Scale.y == parent.Scale.z);

    return transform{
        parent.Position + QuatRotate(parent.Rotation, parent.Scale * child.Position),
        QuatNormalize(parent.Rotation * child.Rotation),
        parent.Scale * child.Scale,
    };
}

static transform&
operator*=(transform& parent, transform child)
{
    parent = parent * child;

    return parent;
}

static transform
TransformInverse(transform* t)
{
    DASSERT(t->Scale.x == t->Scale.y && t->Scale.y == t->Scale.z);

    float3 InvScale{
        t->Scale.x != 0.0f ? 1.0f / t->Scale.x : 0.0f,
        t->Scale.y != 0.0f ? 1.0f / t->Scale.y : 0.0f,
        t->Scale.z != 0.0f ? 1.0f / t->Scale.z : 0.0f,
    };

    quat InvRotation = QuatConjugate(QuatNormalize(t->Rotation));

    return transform{
        QuatRotate(InvRotation, -t->Position) * InvScale,
        InvRotation,
        InvScale,
    };
}

static float4x4
TransformInverseMatrix(transform* t)
{
    float4x4 m = TransformToMatrix(t);

    return InverseF4x4(&m);
}

static float3
TransformPoint(transform* t, float3 p)
{
    return t->Position + QuatRotate(t->Rotation, t->Scale * p);
}

static float3
TransformDirection(transform* t, float3 d)
{
    return QuatRotate(t->Rotation, t->Scale * d);
}

static float3
TransformNormal(transform* t, float3 n)
{
    float3 InvScale{
        t->Scale.x != 0.0f ? 1.0f / t->Scale.x : 0.0f,
        t->Scale.y != 0.0f ? 1.0f / t->Scale.y : 0.0f,
        t->Scale.z != 0.0f ? 1.0f / t->Scale.z : 0.0f,
    };

    return SafeNormFv3(QuatRotate(t->Rotation, n * InvScale));
}

static float3
TransformToParentPoint(transform* Parent, float3 LocalPoint)
{
    return Parent->Position + QuatRotate(Parent->Rotation, Parent->Scale * LocalPoint);
}

static float3
TransformToLocalPoint(transform* Parent, float3 ParentPoint)
{
    float3 d = ParentPoint - Parent->Position;
    quat InvRotation = QuatConjugate(QuatNormalize(Parent->Rotation));
    float3 r = QuatRotate(InvRotation, d);

    return float3{
        Parent->Scale.x != 0.0f ? r.x / Parent->Scale.x : 0.0f,
        Parent->Scale.y != 0.0f ? r.y / Parent->Scale.y : 0.0f,
        Parent->Scale.z != 0.0f ? r.z / Parent->Scale.z : 0.0f,
    };
}
