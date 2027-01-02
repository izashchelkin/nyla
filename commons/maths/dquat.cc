struct dquat
{
    double x, y, z, w;
};

static dquat
DQuatIdentity()
{
    return dquat{0.0, 0.0, 0.0, 1.0};
}

static dquat
DQuatFromAxisAngle(double3 Axis, double Radians)
{
    double3 a = SafeNormDv3(Axis);
    double Half = Radians * 0.5;
    double s = sin(Half);

    return dquat{a.x * s, a.y * s, a.z * s, cos(Half)};
}

static dquat
operator*(dquat a, dquat b)
{
    return dquat{
        MulAdd64(a.w, b.x, MulAdd64(a.x, b.w, DiffOfProductsF64(a.y, b.z, a.z, b.y))),
        MulAdd64(a.w, b.y, MulAdd64(a.y, b.w, DiffOfProductsF64(a.z, b.x, a.x, b.z))),
        MulAdd64(a.w, b.z, MulAdd64(a.z, b.w, DiffOfProductsF64(a.x, b.y, a.y, b.x))),
        MulAdd64(a.w, b.w, -MulAdd64(a.x, b.x, MulAdd64(a.y, b.y, a.z * b.z))),
    };
}

static dquat&
operator*=(dquat& a, dquat b)
{
    a = a * b;

    return a;
}

static double
DQuatDot(dquat a, dquat b)
{
    return MulAdd64(a.x, b.x, MulAdd64(a.y, b.y, MulAdd64(a.z, b.z, a.w * b.w)));
}

static dquat
DQuatConjugate(dquat q)
{
    return dquat{-q.x, -q.y, -q.z, q.w};
}

static dquat
DQuatNormalize(dquat q)
{
    double Len = Sqrt64(DQuatDot(q, q));
    if (Len <= 0.0)
        return DQuatIdentity();

    double Inv = 1.0 / Len;

    return dquat{q.x * Inv, q.y * Inv, q.z * Inv, q.w * Inv};
}

static dquat
DQuatInverse(dquat q)
{
    double LenSqr = DQuatDot(q, q);
    if (LenSqr <= 0.0)
        return DQuatIdentity();

    double Inv = 1.0 / LenSqr;

    return dquat{-q.x * Inv, -q.y * Inv, -q.z * Inv, q.w * Inv};
}

static double3
DQuatRotate(dquat q, double3 v)
{
    double3 u{q.x, q.y, q.z};
    double3 t = CrossDv3(u, v) * 2.0;

    return MulAddDv3(t, q.w, v) + CrossDv3(u, t);
}

static dquat
DQuatFromTwoVectors(double3 From, double3 To)
{
    double3 a = SafeNormDv3(From);
    double3 b = SafeNormDv3(To);
    double d = DotDv3(a, b);
    if (d >= 1.0)
        return DQuatIdentity();

    if (d <= -1.0) {
        double3 Axis = CrossDv3(a, double3{1.0, 0.0, 0.0});
        if (LenSqrDv3(Axis) < 1e-12)
            Axis = CrossDv3(a, double3{0.0, 1.0, 0.0});

        return DQuatFromAxisAngle(Axis, (double)PI);
    }

    double3 c = CrossDv3(a, b);

    return DQuatNormalize(dquat{c.x, c.y, c.z, 1.0 + d});
}

static dquat
DQuatNlerp(dquat a, dquat b, double t)
{
    if (DQuatDot(a, b) < 0.0)
        b = dquat{-b.x, -b.y, -b.z, -b.w};

    return DQuatNormalize(dquat{
        MulAdd64(b.x - a.x, t, a.x),
        MulAdd64(b.y - a.y, t, a.y),
        MulAdd64(b.z - a.z, t, a.z),
        MulAdd64(b.w - a.w, t, a.w),
    });
}

static dquat
DQuatSlerp(dquat a, dquat b, double t)
{
    double d = DQuatDot(a, b);
    if (d < 0.0) {
        b = dquat{-b.x, -b.y, -b.z, -b.w};
        d = -d;
    }

    if (d > 0.9995)
        return DQuatNlerp(a, b, t);

    d = ClampF64(d, -1.0, 1.0);

    double Theta = acos(d);
    double St = sin(Theta);
    double Wa = sin((1.0 - t) * Theta) / St;
    double Wb = sin(t * Theta) / St;

    return dquat{
        MulAdd64(a.x, Wa, b.x * Wb),
        MulAdd64(a.y, Wa, b.y * Wb),
        MulAdd64(a.z, Wa, b.z * Wb),
        MulAdd64(a.w, Wa, b.w * Wb),
    };
}

static double3x3
DQuatToMatrix3(dquat q)
{
    double Xx = q.x * q.x;
    double Yy = q.y * q.y;
    double Zz = q.z * q.z;
    double Xy = q.x * q.y;
    double Xz = q.x * q.z;
    double Yz = q.y * q.z;
    double Wx = q.w * q.x;
    double Wy = q.w * q.y;
    double Wz = q.w * q.z;

    return double3x3{
        double3{MulAdd64(-2.0, Yy + Zz, 1.0), 2.0 * (Xy + Wz), 2.0 * (Xz - Wy)},
        double3{2.0 * (Xy - Wz), MulAdd64(-2.0, Xx + Zz, 1.0), 2.0 * (Yz + Wx)},
        double3{2.0 * (Xz + Wy), 2.0 * (Yz - Wx), MulAdd64(-2.0, Xx + Yy, 1.0)},
    };
}

static double4x4
DQuatToMatrix4(dquat q)
{
    double3x3 r = DQuatToMatrix3(q);

    return double4x4{
        double4{r.Cols[0].x, r.Cols[0].y, r.Cols[0].z, 0.0},
        double4{r.Cols[1].x, r.Cols[1].y, r.Cols[1].z, 0.0},
        double4{r.Cols[2].x, r.Cols[2].y, r.Cols[2].z, 0.0},
        double4{0.0, 0.0, 0.0, 1.0},
    };
}

static dquat
DQuatFromMatrix3(double3x3* m)
{
    double Trace = m->Cols[0].x + m->Cols[1].y + m->Cols[2].z;
    if (Trace > 0.0) {
        double s = Sqrt64(Trace + 1.0) * 2.0;

        return dquat{
            (m->Cols[1].z - m->Cols[2].y) / s,
            (m->Cols[2].x - m->Cols[0].z) / s,
            (m->Cols[0].y - m->Cols[1].x) / s,
            0.25 * s,
        };
    }

    if (m->Cols[0].x > m->Cols[1].y && m->Cols[0].x > m->Cols[2].z) {
        double s = Sqrt64(1.0 + m->Cols[0].x - m->Cols[1].y - m->Cols[2].z) * 2.0;

        return dquat{
            0.25 * s,
            (m->Cols[1].x + m->Cols[0].y) / s,
            (m->Cols[2].x + m->Cols[0].z) / s,
            (m->Cols[1].z - m->Cols[2].y) / s,
        };
    }

    if (m->Cols[1].y > m->Cols[2].z) {
        double s = Sqrt64(1.0 + m->Cols[1].y - m->Cols[0].x - m->Cols[2].z) * 2.0;

        return dquat{
            (m->Cols[1].x + m->Cols[0].y) / s,
            0.25 * s,
            (m->Cols[2].y + m->Cols[1].z) / s,
            (m->Cols[2].x - m->Cols[0].z) / s,
        };
    }

    double s = Sqrt64(1.0 + m->Cols[2].z - m->Cols[0].x - m->Cols[1].y) * 2.0;

    return dquat{
        (m->Cols[2].x + m->Cols[0].z) / s,
        (m->Cols[2].y + m->Cols[1].z) / s,
        0.25 * s,
        (m->Cols[0].y - m->Cols[1].x) / s,
    };
}

static dquat
DQuatFromMatrix4(double4x4* m)
{
    double3x3 Part = RotationPartD4x4(m);

    return DQuatFromMatrix3(&Part);
}

static dquat
DQuatFromEuler(double3 e)
{
    double Cx = cos(e.x * 0.5), sx = sin(e.x * 0.5);
    double Cy = cos(e.y * 0.5), sy = sin(e.y * 0.5);
    double Cz = cos(e.z * 0.5), Sz = sin(e.z * 0.5);

    return dquat{
        MulAdd64(sx * Cy, Cz, Cx * sy * Sz),
        MulAdd64(Cx * sy, Cz, -(sx * Cy * Sz)),
        MulAdd64(Cx * Cy, Sz, sx * sy * Cz),
        MulAdd64(Cx * Cy, Cz, -(sx * sy * Sz)),
    };
}

static double3
DQuatToEuler(dquat q)
{
    double3x3 m = DQuatToMatrix3(q);

    return double3{
        atan2(-m.Cols[2].y, m.Cols[2].z),
        asin(ClampF64(m.Cols[2].x, -1.0, 1.0)),
        atan2(-m.Cols[1].x, m.Cols[0].x),
    };
}

static double4x4
ComposeDQuat(double3 Translation, dquat Rotation, double3 Scale)
{
    double3x3 Rot = DQuatToMatrix3(Rotation);

    return ComposeD4x4(Translation, &Rot, Scale);
}
