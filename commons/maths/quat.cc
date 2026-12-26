struct quat
{
    float x, y, z, w;
};

static quat
QuatIdentity()
{
    return quat{0.0f, 0.0f, 0.0f, 1.0f};
}

static quat
QuatFromAxisAngle(float3 Axis, float Radians)
{
    float3 a = SafeNormFv3(Axis);
    float Half = Radians * 0.5f;
    float s = sinf(Half);

    return quat{a.x * s, a.y * s, a.z * s, cosf(Half)};
}

static quat
QuatFromFloat4(float4 v)
{
    return quat{v.x, v.y, v.z, v.w};
}

static float4
QuatToFloat4(quat q)
{
    return float4{q.x, q.y, q.z, q.w};
}

static quat
operator*(quat a, quat b)
{
    return quat{
        MulAdd32(a.w, b.x, MulAdd32(a.x, b.w, DiffOfProductsF32(a.y, b.z, a.z, b.y))),
        MulAdd32(a.w, b.y, MulAdd32(a.y, b.w, DiffOfProductsF32(a.z, b.x, a.x, b.z))),
        MulAdd32(a.w, b.z, MulAdd32(a.z, b.w, DiffOfProductsF32(a.x, b.y, a.y, b.x))),
        MulAdd32(a.w, b.w, -MulAdd32(a.x, b.x, MulAdd32(a.y, b.y, a.z * b.z))),
    };
}

static quat&
operator*=(quat& a, quat b)
{
    a = a * b;

    return a;
}

static float
QuatDot(quat a, quat b)
{
    return MulAdd32(a.x, b.x, MulAdd32(a.y, b.y, MulAdd32(a.z, b.z, a.w * b.w)));
}

static float
QuatLenSqr(quat q)
{
    return QuatDot(q, q);
}

static quat
QuatConjugate(quat q)
{
    return quat{-q.x, -q.y, -q.z, q.w};
}

static quat
QuatNormalize(quat q)
{
    float Len = Sqrt32(QuatLenSqr(q));
    if (Len <= 0.0f)
        return QuatIdentity();

    float Inv = 1.0f / Len;

    return quat{q.x * Inv, q.y * Inv, q.z * Inv, q.w * Inv};
}

static quat
QuatInverse(quat q)
{
    float LenSqr = QuatLenSqr(q);
    if (LenSqr <= 0.0f)
        return QuatIdentity();

    float Inv = 1.0f / LenSqr;

    return quat{-q.x * Inv, -q.y * Inv, -q.z * Inv, q.w * Inv};
}

static float3
QuatRotate(quat q, float3 v)
{
    float3 u{q.x, q.y, q.z};
    float3 t = CrossFv3(u, v) * 2.0f;

    return MulAddFv3(t, q.w, v) + CrossFv3(u, t);
}

static quat
QuatFromTwoVectors(float3 From, float3 To)
{
    float3 a = SafeNormFv3(From);
    float3 b = SafeNormFv3(To);
    float d = DotFv3(a, b);
    if (d >= 1.0f)
        return QuatIdentity();

    if (d <= -1.0f) {
        float3 Axis = CrossFv3(a, float3{1.0f, 0.0f, 0.0f});
        if (LenSqrFv3(Axis) < 1e-6f)
            Axis = CrossFv3(a, float3{0.0f, 1.0f, 0.0f});

        return QuatFromAxisAngle(Axis, (float)PI);
    }

    float3 c = CrossFv3(a, b);

    return QuatNormalize({c.x, c.y, c.z, 1.0f + d});
}

static quat
QuatNlerp(quat a, quat b, float t)
{
    if (QuatDot(a, b) < 0.0f)
        b = quat{-b.x, -b.y, -b.z, -b.w};

    quat r{
        MulAdd32(b.x - a.x, t, a.x),
        MulAdd32(b.y - a.y, t, a.y),
        MulAdd32(b.z - a.z, t, a.z),
        MulAdd32(b.w - a.w, t, a.w),
    };

    return QuatNormalize(r);
}

static quat
QuatSlerp(quat a, quat b, float t)
{
    float d = QuatDot(a, b);
    if (d < 0.0f) {
        b = quat{-b.x, -b.y, -b.z, -b.w};
        d = -d;
    }

    if (d > 0.9995f)
        return QuatNlerp(a, b, t);

    d = ClampF32(d, -1.0f, 1.0f);

    float Theta = acosf(d);
    float St = sinf(Theta);
    float Wa = sinf((1.0f - t) * Theta) / St;
    float Wb = sinf(t * Theta) / St;

    return quat{
        MulAdd32(a.x, Wa, b.x * Wb),
        MulAdd32(a.y, Wa, b.y * Wb),
        MulAdd32(a.z, Wa, b.z * Wb),
        MulAdd32(a.w, Wa, b.w * Wb),
    };
}

static float3x3
QuatToMatrix3(quat q)
{
    float Xx = q.x * q.x;
    float Yy = q.y * q.y;
    float Zz = q.z * q.z;
    float Xy = q.x * q.y;
    float Xz = q.x * q.z;
    float Yz = q.y * q.z;
    float Wx = q.w * q.x;
    float Wy = q.w * q.y;
    float Wz = q.w * q.z;

    return float3x3{
        float3{MulAdd32(-2.0f, Yy + Zz, 1.0f), 2.0f * (Xy + Wz), 2.0f * (Xz - Wy)},
        float3{2.0f * (Xy - Wz), MulAdd32(-2.0f, Xx + Zz, 1.0f), 2.0f * (Yz + Wx)},
        float3{2.0f * (Xz + Wy), 2.0f * (Yz - Wx), MulAdd32(-2.0f, Xx + Yy, 1.0f)},
    };
}

static float4x4
QuatToMatrix4(quat q)
{
    float3x3 r = QuatToMatrix3(q);

    return float4x4{
        float4{r.Cols[0].x, r.Cols[0].y, r.Cols[0].z, 0.0f},
        float4{r.Cols[1].x, r.Cols[1].y, r.Cols[1].z, 0.0f},
        float4{r.Cols[2].x, r.Cols[2].y, r.Cols[2].z, 0.0f},
        float4{0.0f, 0.0f, 0.0f, 1.0f},
    };
}

static quat
QuatFromMatrix3(float3x3* m)
{
    float Trace = m->Cols[0].x + m->Cols[1].y + m->Cols[2].z;
    if (Trace > 0.0f) {
        float s = Sqrt32(Trace + 1.0f) * 2.0f;

        return quat{
            (m->Cols[1].z - m->Cols[2].y) / s,
            (m->Cols[2].x - m->Cols[0].z) / s,
            (m->Cols[0].y - m->Cols[1].x) / s,
            0.25f * s,
        };
    }

    if (m->Cols[0].x > m->Cols[1].y && m->Cols[0].x > m->Cols[2].z) {
        float s = Sqrt32(1.0f + m->Cols[0].x - m->Cols[1].y - m->Cols[2].z) * 2.0f;

        return quat{
            0.25f * s,
            (m->Cols[1].x + m->Cols[0].y) / s,
            (m->Cols[2].x + m->Cols[0].z) / s,
            (m->Cols[1].z - m->Cols[2].y) / s,
        };
    }

    if (m->Cols[1].y > m->Cols[2].z) {
        float s = Sqrt32(1.0f + m->Cols[1].y - m->Cols[0].x - m->Cols[2].z) * 2.0f;

        return quat{
            (m->Cols[1].x + m->Cols[0].y) / s,
            0.25f * s,
            (m->Cols[2].y + m->Cols[1].z) / s,
            (m->Cols[2].x - m->Cols[0].z) / s,
        };
    }

    float s = Sqrt32(1.0f + m->Cols[2].z - m->Cols[0].x - m->Cols[1].y) * 2.0f;

    return quat{
        (m->Cols[2].x + m->Cols[0].z) / s,
        (m->Cols[2].y + m->Cols[1].z) / s,
        0.25f * s,
        (m->Cols[0].y - m->Cols[1].x) / s,
    };
}

static quat
QuatFromMatrix4(float4x4* m)
{
    float3x3 Part = RotationPartF4x4(m);

    return QuatFromMatrix3(&Part);
}

static quat
QuatFromEuler(float3 e)
{
    float Cx = cosf(e.x * 0.5f), sx = sinf(e.x * 0.5f);
    float Cy = cosf(e.y * 0.5f), sy = sinf(e.y * 0.5f);
    float Cz = cosf(e.z * 0.5f), Sz = sinf(e.z * 0.5f);

    return quat{
        MulAdd32(sx * Cy, Cz, Cx * sy * Sz),
        MulAdd32(Cx * sy, Cz, -(sx * Cy * Sz)),
        MulAdd32(Cx * Cy, Sz, sx * sy * Cz),
        MulAdd32(Cx * Cy, Cz, -(sx * sy * Sz)),
    };
}

static float3
QuatToEuler(quat q)
{
    float3x3 m = QuatToMatrix3(q);

    return float3{
        atan2f(-m.Cols[2].y, m.Cols[2].z),
        asinf(ClampF32(m.Cols[2].x, -1.0f, 1.0f)),
        atan2f(-m.Cols[1].x, m.Cols[0].x),
    };
}

static float4x4
ComposeQuat(float3 Translation, quat Rotation, float3 Scale)
{
    float3x3 Rot = QuatToMatrix3(Rotation);

    return ComposeF4x4(Translation, &Rot, Scale);
}

static void
QuatToAxisAngle(quat q, float3* Axis, float* Radians)
{
    q = QuatNormalize(q);

    float s = Sqrt32(MaxF32(0.0f, MulAdd32(-q.w, q.w, 1.0f)));
    if (s < 1e-6f) {
        *Axis = float3{1.0f, 0.0f, 0.0f};
        *Radians = 0.0f;
        return;
    }

    *Axis = float3{q.x / s, q.y / s, q.z / s};
    *Radians = 2.0f * acosf(ClampF32(q.w, -1.0f, 1.0f));
}
