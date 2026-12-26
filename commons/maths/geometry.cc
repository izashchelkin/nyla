struct ray
{
    float3 Origin;
    float3 Direction;
};

struct plane
{
    float3 Normal;
    float  Distance;
};

struct sphere
{
    float3 Center;
    float  Radius;
};

struct aabb
{
    float3 Min;
    float3 Max;
};

struct obb
{
    float3   Center;
    float3   Extents;
    float3x3 Axes;
};

struct triangle
{
    float3 A;
    float3 B;
    float3 C;
};

struct frustum
{
    plane Planes[6];
};

#define GEOM_EPSILON 1e-8f

static plane
PlaneFromPointNormal(float3 Point, float3 Normal)
{
    float3 n = SafeNormFv3(Normal);

    return plane{n, DotFv3(n, Point)};
}

static plane
PlaneFromTriangle(triangle* Tri)
{
    float3 n = SafeNormFv3(CrossFv3(Tri->B - Tri->A, Tri->C - Tri->A));

    return plane{n, DotFv3(n, Tri->A)};
}

static aabb
AabbFromMinMax(float3 Lo, float3 Hi)
{
    return aabb{MinFv3(Lo, Hi), MaxFv3(Lo, Hi)};
}

static aabb
AabbUnion(aabb* a, aabb* b)
{
    return aabb{MinFv3(a->Min, b->Min), MaxFv3(a->Max, b->Max)};
}

static bool
AabbContains(aabb* Box, float3 p)
{
    return p.x >= Box->Min.x && p.x <= Box->Max.x && p.y >= Box->Min.y && p.y <= Box->Max.y && p.z >= Box->Min.z &&
           p.z <= Box->Max.z;
}

static obb
ObbFromAabb(aabb* Box)
{
    return obb{
        (Box->Min + Box->Max) * 0.5f,
        (Box->Max - Box->Min) * 0.5f,
        IDENTITY_3X3,
    };
}

static float3
ClosestPointOnSegment(float3 a, float3 b, float3 p)
{
    float3 Ab = b - a;
    float Denom = DotFv3(Ab, Ab);
    if (Denom <= GEOM_EPSILON)
        return a;

    float t = ClampF32(DotFv3(p - a, Ab) / Denom, 0.0f, 1.0f);

    return MulAddFv3(Ab, t, a);
}

static float3
ClosestPointOnLine(float3 a, float3 b, float3 p)
{
    float3 Ab = b - a;
    float Denom = DotFv3(Ab, Ab);
    if (Denom <= GEOM_EPSILON)
        return a;

    return MulAddFv3(Ab, DotFv3(p - a, Ab) / Denom, a);
}

static float3
ClosestPointOnRay(ray* r, float3 p)
{
    float Denom = DotFv3(r->Direction, r->Direction);
    if (Denom <= GEOM_EPSILON)
        return r->Origin;

    float t = MaxF32(DotFv3(p - r->Origin, r->Direction) / Denom, 0.0f);

    return MulAddFv3(r->Direction, t, r->Origin);
}

static float3
ClosestPointOnPlane(plane* p, float3 Point)
{
    return MulAddFv3(p->Normal, p->Distance - DotFv3(p->Normal, Point), Point);
}

static float3
ClosestPointOnSphere(sphere* s, float3 Point)
{
    float3 d = Point - s->Center;
    float Length = LenFv3(d);
    if (Length <= GEOM_EPSILON)
        return s->Center + float3{s->Radius, 0.0f, 0.0f};

    if (Length <= s->Radius)
        return Point;

    return MulAddFv3(d, s->Radius / Length, s->Center);
}

static float3
ClosestPointOnAabb(aabb* Box, float3 p)
{
    return ClampFv3(p, Box->Min, Box->Max);
}

static float3
ClosestPointOnObb(obb* Box, float3 p)
{
    float3 d = p - Box->Center;
    float3 Local{
        DotFv3(d, Box->Axes.Cols[0]),
        DotFv3(d, Box->Axes.Cols[1]),
        DotFv3(d, Box->Axes.Cols[2]),
    };

    Local = ClampFv3(Local, -Box->Extents, Box->Extents);

    return MulAddFv3(Box->Axes.Cols[2], Local.z, MulAddFv3(Box->Axes.Cols[1], Local.y, MulAddFv3(Box->Axes.Cols[0], Local.x, Box->Center)));
}

static float3
ClosestPointOnTriangle(triangle* Tri, float3 p)
{
    float3 a = Tri->A, b = Tri->B, c = Tri->C;
    float3 Ab = b - a;
    float3 Ac = c - a;
    float3 Ap = p - a;

    float D1 = DotFv3(Ab, Ap);
    float D2 = DotFv3(Ac, Ap);
    if (D1 <= 0.0f && D2 <= 0.0f)
        return a;

    float3 Bp = p - b;
    float D3 = DotFv3(Ab, Bp);
    float D4 = DotFv3(Ac, Bp);
    if (D3 >= 0.0f && D4 <= D3)
        return b;

    float Vc = DiffOfProductsF32(D1, D4, D3, D2);
    if (Vc <= 0.0f && D1 >= 0.0f && D3 <= 0.0f)
        return MulAddFv3(Ab, D1 / (D1 - D3), a);

    float3 Cp = p - c;
    float D5 = DotFv3(Ab, Cp);
    float D6 = DotFv3(Ac, Cp);
    if (D6 >= 0.0f && D5 <= D6)
        return c;

    float Vb = DiffOfProductsF32(D5, D2, D1, D6);
    if (Vb <= 0.0f && D2 >= 0.0f && D6 <= 0.0f)
        return MulAddFv3(Ac, D2 / (D2 - D6), a);

    float Va = DiffOfProductsF32(D3, D6, D5, D4);
    if (Va <= 0.0f && (D4 - D3) >= 0.0f && (D5 - D6) >= 0.0f)
        return MulAddFv3(c - b, (D4 - D3) / ((D4 - D3) + (D5 - D6)), b);

    float Denom = 1.0f / (Va + Vb + Vc);

    return MulAddFv3(Ac, Vc * Denom, MulAddFv3(Ab, Vb * Denom, a));
}

static bool
RayPlane(ray* r, plane* p, float* t)
{
    float Denom = DotFv3(r->Direction, p->Normal);
    if (AbsF32(Denom) < GEOM_EPSILON)
        return false;

    float Hit = (p->Distance - DotFv3(r->Origin, p->Normal)) / Denom;
    if (Hit < 0.0f)
        return false;

    *t = Hit;

    return true;
}

static bool
RaySphere(ray* r, sphere* s, float* T0, float* T1)
{
    float3 Oc = r->Origin - s->Center;
    float a = DotFv3(r->Direction, r->Direction);
    float b = 2.0f * DotFv3(Oc, r->Direction);
    float c = MulAdd32(-s->Radius, s->Radius, DotFv3(Oc, Oc));
    float Disc = DiffOfProductsF32(b, b, 4.0f * a, c);
    if (Disc < 0.0f)
        return false;

    if (a <= GEOM_EPSILON)
        return false;

    float Sq = Sqrt32(Disc);
    float Near = (-b - Sq) / (2.0f * a);
    float Far = (-b + Sq) / (2.0f * a);
    if (Far < 0.0f)
        return false;

    *T0 = Near;
    *T1 = Far;

    return true;
}

static bool
RayAabb(ray* r, aabb* Box, float* TEnter, float* TExit)
{
    float Tmin = -1e30f;
    float Tmax = 1e30f;

    for (int Axis = 0; Axis < 3; ++Axis) {
        float o = ((float*)&r->Origin)[Axis];
        float d = ((float*)&r->Direction)[Axis];
        float Lo = ((float*)&Box->Min)[Axis];
        float Hi = ((float*)&Box->Max)[Axis];

        if (AbsF32(d) < GEOM_EPSILON) {
            if (o < Lo || o > Hi)
                return false;

            continue;
        }

        float T1 = (Lo - o) / d;
        float T2 = (Hi - o) / d;
        if (T1 > T2) {
            float Tmp = T1;
            T1 = T2;
            T2 = Tmp;
        }

        Tmin = MaxF32(Tmin, T1);
        Tmax = MinF32(Tmax, T2);
        if (Tmin > Tmax)
            return false;
    }

    if (Tmax < 0.0f)
        return false;

    *TEnter = Tmin;
    *TExit = Tmax;

    return true;
}

static bool
RayObb(ray* r, obb* Box, float* TEnter, float* TExit)
{
    float3 d = r->Origin - Box->Center;

    ray Local{
        {
            DotFv3(Box->Axes.Cols[0], d),
            DotFv3(Box->Axes.Cols[1], d),
            DotFv3(Box->Axes.Cols[2], d),
        },
        {
            DotFv3(Box->Axes.Cols[0], r->Direction),
            DotFv3(Box->Axes.Cols[1], r->Direction),
            DotFv3(Box->Axes.Cols[2], r->Direction),
        },
    };

    aabb LocalBox{-Box->Extents, Box->Extents};

    return RayAabb(&Local, &LocalBox, TEnter, TExit);
}

static bool
RayTriangle(ray* r, triangle* Tri, float* t, float* u, float* v)
{
    float3 E1 = Tri->B - Tri->A;
    float3 E2 = Tri->C - Tri->A;
    float3 Pv = CrossFv3(r->Direction, E2);
    float Det = DotFv3(E1, Pv);
    if (AbsF32(Det) < GEOM_EPSILON)
        return false;

    float InvDet = 1.0f / Det;
    float3 Tv = r->Origin - Tri->A;
    float Bu = DotFv3(Tv, Pv) * InvDet;
    if (Bu < 0.0f || Bu > 1.0f)
        return false;

    float3 Qv = CrossFv3(Tv, E1);
    float Bv = DotFv3(r->Direction, Qv) * InvDet;
    if (Bv < 0.0f || Bu + Bv > 1.0f)
        return false;

    float Hit = DotFv3(E2, Qv) * InvDet;
    if (Hit < 0.0f)
        return false;

    *t = Hit;
    *u = Bu;
    *v = Bv;

    return true;
}

static bool
PlaneSphere(plane* p, sphere* s)
{
    return AbsF32(DotFv3(p->Normal, s->Center) - p->Distance) <= s->Radius;
}

static bool
PlaneAabb(plane* p, aabb* Box)
{
    float3 c = (Box->Min + Box->Max) * 0.5f;
    float3 e = (Box->Max - Box->Min) * 0.5f;
    float Dist = DotFv3(p->Normal, c) - p->Distance;
    float r = DotFv3(e, AbsFv3(p->Normal));

    return AbsF32(Dist) <= r;
}

static bool
PlaneObb(plane* p, obb* Box)
{
    float Dist = DotFv3(p->Normal, Box->Center) - p->Distance;
    float r = DotFv3(Box->Extents, AbsFv3(TransposeF3x3(&Box->Axes) * p->Normal));

    return AbsF32(Dist) <= r;
}

static bool
PlaneTriangle(plane* p, triangle* Tri)
{
    float Da = DotFv3(p->Normal, Tri->A) - p->Distance;
    float Db = DotFv3(p->Normal, Tri->B) - p->Distance;
    float Dc = DotFv3(p->Normal, Tri->C) - p->Distance;

    bool AllPos = Da > 0.0f && Db > 0.0f && Dc > 0.0f;
    bool AllNeg = Da < 0.0f && Db < 0.0f && Dc < 0.0f;

    return !AllPos && !AllNeg;
}

static bool
SphereSphere(sphere* a, sphere* b)
{
    float r = a->Radius + b->Radius;

    return LenSqrFv3(a->Center - b->Center) <= r * r;
}

static bool
SphereAabb(sphere* s, aabb* Box)
{
    float3 Closest = ClosestPointOnAabb(Box, s->Center);

    return LenSqrFv3(Closest - s->Center) <= s->Radius * s->Radius;
}

static bool
SphereObb(sphere* s, obb* Box)
{
    float3 Closest = ClosestPointOnObb(Box, s->Center);

    return LenSqrFv3(Closest - s->Center) <= s->Radius * s->Radius;
}

static bool
SphereTriangle(sphere* s, triangle* Tri)
{
    float3 Closest = ClosestPointOnTriangle(Tri, s->Center);

    return LenSqrFv3(Closest - s->Center) <= s->Radius * s->Radius;
}

static bool
AabbAabb(aabb* a, aabb* b)
{
    return a->Min.x <= b->Max.x && a->Max.x >= b->Min.x && a->Min.y <= b->Max.y && a->Max.y >= b->Min.y &&
           a->Min.z <= b->Max.z && a->Max.z >= b->Min.z;
}

static bool
ObbObb(obb* a, obb* b)
{
    float3 Axes[15] = {
        a->Axes.Cols[0], a->Axes.Cols[1], a->Axes.Cols[2], b->Axes.Cols[0], b->Axes.Cols[1], b->Axes.Cols[2],
    };

    int Count = 6;

    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            float3 c = CrossFv3(a->Axes.Cols[i], b->Axes.Cols[j]);
            if (LenSqrFv3(c) > GEOM_EPSILON)
                Axes[Count++] = c;
        }
    }

    float3 d = b->Center - a->Center;

    for (int i = 0; i < Count; ++i) {
        float3 Axis = SafeNormFv3(Axes[i]);

        float Ra = DotFv3(a->Extents, AbsFv3(TransposeF3x3(&a->Axes) * Axis));

        float Rb = DotFv3(b->Extents, AbsFv3(TransposeF3x3(&b->Axes) * Axis));
        if (AbsF32(DotFv3(Axis, d)) > Ra + Rb)
            return false;
    }

    return true;
}

static bool
AabbObb(aabb* a, obb* b)
{
    obb Box = ObbFromAabb(a);

    return ObbObb(&Box, b);
}

static bool
TriangleAabb(triangle* Tri, aabb* Box)
{
    float3 c = (Box->Min + Box->Max) * 0.5f;
    float3 e = (Box->Max - Box->Min) * 0.5f;

    float3 V0 = Tri->A - c;
    float3 V1 = Tri->B - c;
    float3 V2 = Tri->C - c;

    float3 F0 = V1 - V0;
    float3 F1 = V2 - V1;
    float3 F2 = V0 - V2;

    float3 EdgeAxes[3] = {F0, F1, F2};

    for (int i = 0; i < 3; ++i) {
        float3 Axis = CrossFv3(float3{1.0f, 0.0f, 0.0f}, EdgeAxes[i]);
        float P0 = DotFv3(Axis, V0), p1 = DotFv3(Axis, V1), p2 = DotFv3(Axis, V2);
        float r = DotFv3(e, AbsFv3(Axis));
        if (MinF32(P0, MinF32(p1, p2)) > r)
            return false;

        if (MaxF32(P0, MaxF32(p1, p2)) < -r)
            return false;

        Axis = CrossFv3(float3{0.0f, 1.0f, 0.0f}, EdgeAxes[i]);
        P0 = DotFv3(Axis, V0);
        p1 = DotFv3(Axis, V1);
        p2 = DotFv3(Axis, V2);
        r = DotFv3(e, AbsFv3(Axis));
        if (MinF32(P0, MinF32(p1, p2)) > r)
            return false;

        if (MaxF32(P0, MaxF32(p1, p2)) < -r)
            return false;

        Axis = CrossFv3(float3{0.0f, 0.0f, 1.0f}, EdgeAxes[i]);
        P0 = DotFv3(Axis, V0);
        p1 = DotFv3(Axis, V1);
        p2 = DotFv3(Axis, V2);
        r = DotFv3(e, AbsFv3(Axis));
        if (MinF32(P0, MinF32(p1, p2)) > r)
            return false;

        if (MaxF32(P0, MaxF32(p1, p2)) < -r)
            return false;
    }

    for (int Axis = 0; Axis < 3; ++Axis) {
        float Mn =
            MinF32(((float*)&V0)[Axis], MinF32(((float*)&V1)[Axis], ((float*)&V2)[Axis]));

        float Mx =
            MaxF32(((float*)&V0)[Axis], MaxF32(((float*)&V1)[Axis], ((float*)&V2)[Axis]));

        float Ext = ((float*)&e)[Axis];
        if (Mn > Ext || Mx < -Ext)
            return false;
    }

    float3 n = CrossFv3(F0, F1);
    float d = DotFv3(n, V0);
    float r = DotFv3(e, AbsFv3(n));

    return d <= r && d >= -r;
}

static bool
AabbTriangle(aabb* Box, triangle* Tri)
{
    return TriangleAabb(Tri, Box);
}

static bool
ObbTriangle(obb* Box, triangle* Tri)
{
    triangle Local{
        {
            DotFv3(Tri->A - Box->Center, Box->Axes.Cols[0]),
            DotFv3(Tri->A - Box->Center, Box->Axes.Cols[1]),
            DotFv3(Tri->A - Box->Center, Box->Axes.Cols[2]),
        },
        {
            DotFv3(Tri->B - Box->Center, Box->Axes.Cols[0]),
            DotFv3(Tri->B - Box->Center, Box->Axes.Cols[1]),
            DotFv3(Tri->B - Box->Center, Box->Axes.Cols[2]),
        },
        {
            DotFv3(Tri->C - Box->Center, Box->Axes.Cols[0]),
            DotFv3(Tri->C - Box->Center, Box->Axes.Cols[1]),
            DotFv3(Tri->C - Box->Center, Box->Axes.Cols[2]),
        },
    };

    aabb LocalBox{-Box->Extents, Box->Extents};

    return TriangleAabb(&Local, &LocalBox);
}

static bool
PlanePlane(plane* a, plane* b, float3* Point, float3* Direction)
{
    float3 d = CrossFv3(a->Normal, b->Normal);
    float Det = DotFv3(d, d);
    if (Det < GEOM_EPSILON)
        return false;

    *Direction = d;
    *Point = MulAddFv3(CrossFv3(b->Normal, d), a->Distance, CrossFv3(d, a->Normal) * b->Distance) * (1.0f / Det);

    return true;
}

static bool
TriangleTriangle(triangle* a, triangle* b)
{
    float3 Axes[17];
    Axes[0] = CrossFv3(a->B - a->A, a->C - a->A);
    Axes[1] = CrossFv3(b->B - b->A, b->C - b->A);

    float3 AEdges[3] = {a->B - a->A, a->C - a->B, a->A - a->C};
    float3 BEdges[3] = {b->B - b->A, b->C - b->B, b->A - b->C};

    int Count = 2;

    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j)
            Axes[Count++] = CrossFv3(AEdges[i], BEdges[j]);
    }

    float3 ANormal = SafeNormFv3(Axes[0]);
    float3 BNormal = SafeNormFv3(Axes[1]);
    if (LenSqrFv3(CrossFv3(ANormal, BNormal)) <= GEOM_EPSILON) {
        for (int i = 0; i < 3; ++i) {
            Axes[Count++] = CrossFv3(ANormal, AEdges[i]);
            Axes[Count++] = CrossFv3(BNormal, BEdges[i]);
        }
    }

    for (int i = 0; i < Count; ++i) {
        if (LenSqrFv3(Axes[i]) <= GEOM_EPSILON)
            continue;

        float3 Axis = SafeNormFv3(Axes[i]);

        float Ap0 = DotFv3(Axis, a->A), ap1 = DotFv3(Axis, a->B), ap2 = DotFv3(Axis, a->C);
        float Bp0 = DotFv3(Axis, b->A), bp1 = DotFv3(Axis, b->B), bp2 = DotFv3(Axis, b->C);

        float Amin = MinF32(Ap0, MinF32(ap1, ap2));
        float Amax = MaxF32(Ap0, MaxF32(ap1, ap2));
        float Bmin = MinF32(Bp0, MinF32(bp1, bp2));
        float Bmax = MaxF32(Bp0, MaxF32(bp1, bp2));
        if (Amax < Bmin || Bmax < Amin)
            return false;
    }

    return true;
}

static void
ClosestPointsRayRay(ray* a, ray* b, float* s, float* t)
{
    float3 D1 = a->Direction;
    float3 D2 = b->Direction;
    float3 r = a->Origin - b->Origin;

    float Aa = DotFv3(D1, D1);
    float Bb = DotFv3(D1, D2);
    float Cc = DotFv3(D2, D2);
    float Dd = DotFv3(D1, r);
    float Ee = DotFv3(D2, r);

    float Denom = DiffOfProductsF32(Aa, Cc, Bb, Bb);
    if (AbsF32(Denom) <= GEOM_EPSILON) {
        *s = 0.0f;
        *t = Cc > GEOM_EPSILON ? Ee / Cc : 0.0f;
    } else {
        *s = DiffOfProductsF32(Bb, Ee, Cc, Dd) / Denom;
        *t = DiffOfProductsF32(Aa, Ee, Bb, Dd) / Denom;

        if (*s < 0.0f) {
            *s = 0.0f;
            *t = Cc > GEOM_EPSILON ? Ee / Cc : 0.0f;
        } else if (*t < 0.0f) {
            *t = 0.0f;
            *s = Aa > GEOM_EPSILON ? -Dd / Aa : 0.0f;
        }
    }

    *s = MaxF32(*s, 0.0f);
    *t = MaxF32(*t, 0.0f);
}

static void
ClosestPointsSegmentSegment(float3 P0, float3 P1, float3 Q0, float3 Q1, float* s, float* t)
{
    float3 D1 = P1 - P0;
    float3 D2 = Q1 - Q0;
    float3 r = P0 - Q0;

    float a = DotFv3(D1, D1);
    float e = DotFv3(D2, D2);
    float f = DotFv3(D2, r);
    float b = DotFv3(D1, D2);

    if (a <= GEOM_EPSILON && e <= GEOM_EPSILON) {
        *s = 0.0f;
        *t = 0.0f;
        return;
    }

    if (a <= GEOM_EPSILON) {
        *s = 0.0f;
        *t = ClampF32(f / e, 0.0f, 1.0f);
    } else {
        float c = DotFv3(D1, r);

        if (e <= GEOM_EPSILON) {
            *t = 0.0f;
            *s = ClampF32(-c / a, 0.0f, 1.0f);
        } else {
            float Denom = DiffOfProductsF32(a, e, b, b);

            *s = Denom > GEOM_EPSILON ? ClampF32(DiffOfProductsF32(b, f, c, e) / Denom, 0.0f, 1.0f) : 0.0f;
            *t = MulAdd32(b, *s, f) / e;
            if (*t < 0.0f) {
                *t = 0.0f;
                *s = ClampF32(-c / a, 0.0f, 1.0f);
            } else if (*t > 1.0f) {
                *t = 1.0f;
                *s = ClampF32((b - c) / a, 0.0f, 1.0f);
            }
        }
    }

    if (*s < 0.0f) {
        *s = 0.0f;
        *t = ClampF32(f / e, 0.0f, 1.0f);
    } else if (*s > 1.0f) {
        *s = 1.0f;
        *t = ClampF32((f + b) / e, 0.0f, 1.0f);
    }
}

static plane
PlaneFromCoefficients(float4 c)
{
    float3 n{c.x, c.y, c.z};
    float Length = LenFv3(n);
    if (Length <= GEOM_EPSILON)
        return plane{{0.0f, 0.0f, 1.0f}, 0.0f};

    return plane{n * (1.0f / Length), -c.w / Length};
}

static frustum
FrustumFromViewProjection(float4x4* m)
{
    float4 R0{m->Cols[0].x, m->Cols[1].x, m->Cols[2].x, m->Cols[3].x};
    float4 R1{m->Cols[0].y, m->Cols[1].y, m->Cols[2].y, m->Cols[3].y};
    float4 R2{m->Cols[0].z, m->Cols[1].z, m->Cols[2].z, m->Cols[3].z};
    float4 R3{m->Cols[0].w, m->Cols[1].w, m->Cols[2].w, m->Cols[3].w};

    frustum f;

    f.Planes[0] = PlaneFromCoefficients(R3 + R0);
    f.Planes[1] = PlaneFromCoefficients(R3 - R0);
    f.Planes[2] = PlaneFromCoefficients(R3 + R1);
    f.Planes[3] = PlaneFromCoefficients(R3 - R1);
    f.Planes[4] = PlaneFromCoefficients(R2);
    f.Planes[5] = PlaneFromCoefficients(R3 - R2);

    return f;
}

static bool
FrustumCullPoint(frustum* f, float3 p)
{
    for (int i = 0; i < 6; ++i) {
        if (DotFv3(f->Planes[i].Normal, p) - f->Planes[i].Distance < 0.0f)
            return false;
    }

    return true;
}

static bool
FrustumCullSphere(frustum* f, sphere* s)
{
    for (int i = 0; i < 6; ++i) {
        if (DotFv3(f->Planes[i].Normal, s->Center) - f->Planes[i].Distance < -s->Radius)
            return false;
    }

    return true;
}

static bool
FrustumCullAabb(frustum* f, aabb* Box)
{
    for (int i = 0; i < 6; ++i) {
        float3 n = f->Planes[i].Normal;

        float3 Pv{
            n.x >= 0.0f ? Box->Max.x : Box->Min.x,
            n.y >= 0.0f ? Box->Max.y : Box->Min.y,
            n.z >= 0.0f ? Box->Max.z : Box->Min.z,
        };

        if (DotFv3(n, Pv) - f->Planes[i].Distance < 0.0f)
            return false;
    }

    return true;
}

static bool
FrustumCullObb(frustum* f, obb* Box)
{
    for (int i = 0; i < 6; ++i) {
        float3 n = f->Planes[i].Normal;

        float3 Pv = Box->Center;
        Pv = MulAddFv3(Box->Axes.Cols[0], DotFv3(n, Box->Axes.Cols[0]) >= 0.0f ? Box->Extents.x : -Box->Extents.x, Pv);
        Pv = MulAddFv3(Box->Axes.Cols[1], DotFv3(n, Box->Axes.Cols[1]) >= 0.0f ? Box->Extents.y : -Box->Extents.y, Pv);
        Pv = MulAddFv3(Box->Axes.Cols[2], DotFv3(n, Box->Axes.Cols[2]) >= 0.0f ? Box->Extents.z : -Box->Extents.z, Pv);
        if (DotFv3(n, Pv) - f->Planes[i].Distance < 0.0f)
            return false;
    }

    return true;
}
