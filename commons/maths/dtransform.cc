struct dtransform
{
    double3 Position;
    dquat   Rotation;
    double3 Scale;
};

static dtransform
DTransformIdentity()
{
    return dtransform{{0.0, 0.0, 0.0}, {0.0, 0.0, 0.0, 1.0}, {1.0, 1.0, 1.0}};
}

static double4x4
DTransformToMatrix(dtransform* t)
{
    double3x3 Rotation = DQuatToMatrix3(t->Rotation);

    return ComposeD4x4(t->Position, &Rotation, t->Scale);
}

static dtransform
TransformFromMatrixD4x4(double4x4* m)
{
    dtransform t;

    double3x3 Rotation;
    DecomposeD4x4(m, &t.Position, &Rotation, &t.Scale);
    t.Rotation = DQuatFromMatrix3(&Rotation);

    return t;
}

static dtransform
operator*(dtransform parent, dtransform child)
{
    DASSERT(parent.Scale.x == parent.Scale.y && parent.Scale.y == parent.Scale.z);

    return dtransform{
        parent.Position + DQuatRotate(parent.Rotation, parent.Scale * child.Position),
        DQuatNormalize(parent.Rotation * child.Rotation),
        parent.Scale * child.Scale,
    };
}

static dtransform&
operator*=(dtransform& parent, dtransform child)
{
    parent = parent * child;

    return parent;
}

static dtransform
DTransformInverse(dtransform* t)
{
    DASSERT(t->Scale.x == t->Scale.y && t->Scale.y == t->Scale.z);

    double3 InvScale{
        t->Scale.x != 0.0 ? 1.0 / t->Scale.x : 0.0,
        t->Scale.y != 0.0 ? 1.0 / t->Scale.y : 0.0,
        t->Scale.z != 0.0 ? 1.0 / t->Scale.z : 0.0,
    };

    dquat InvRotation = DQuatConjugate(DQuatNormalize(t->Rotation));

    return dtransform{
        DQuatRotate(InvRotation, -t->Position) * InvScale,
        InvRotation,
        InvScale,
    };
}

static double4x4
DTransformInverseMatrix(dtransform* t)
{
    double4x4 m = DTransformToMatrix(t);

    return InverseD4x4(&m);
}

static double3
DTransformPoint(dtransform* t, double3 p)
{
    return t->Position + DQuatRotate(t->Rotation, t->Scale * p);
}

static double3
DTransformDirection(dtransform* t, double3 d)
{
    return DQuatRotate(t->Rotation, t->Scale * d);
}

static double3
DTransformNormal(dtransform* t, double3 n)
{
    double3 InvScale{
        t->Scale.x != 0.0 ? 1.0 / t->Scale.x : 0.0,
        t->Scale.y != 0.0 ? 1.0 / t->Scale.y : 0.0,
        t->Scale.z != 0.0 ? 1.0 / t->Scale.z : 0.0,
    };

    return SafeNormDv3(DQuatRotate(t->Rotation, n * InvScale));
}
