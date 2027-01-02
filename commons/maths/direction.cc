static void
DirectionToLatLon(float3 Dir, float* Latitude, float* Longitude)
{
    float3 d = SafeNormFv3(Dir);

    *Latitude = asinf(ClampF32(d.y, -1.0f, 1.0f));
    *Longitude = atan2f(d.z, d.x);
}

static float3
LatLonToDirection(float Latitude, float Longitude)
{
    float Cl = cosf(Latitude);

    return float3{Cl * cosf(Longitude), sinf(Latitude), Cl * sinf(Longitude)};
}

static void
CartesianToSpherical(float3 v, float* Radius, float* Theta, float* Phi)
{
    *Radius = LenFv3(v);
    if (*Radius <= 0.0f) {
        *Theta = 0.0f;
        *Phi = 0.0f;
        return;
    }

    *Theta = acosf(ClampF32(v.z / *Radius, -1.0f, 1.0f));
    *Phi = atan2f(v.y, v.x);
}

static float3
SphericalToCartesian(float Radius, float Theta, float Phi)
{
    float St = sinf(Theta);

    return float3{Radius * St * cosf(Phi), Radius * St * sinf(Phi), Radius * cosf(Theta)};
}

static float3
SlerpDirection(float3 a, float3 b, float t)
{
    float3 x = SafeNormFv3(a);
    float3 y = SafeNormFv3(b);
    float d = ClampF32(DotFv3(x, y), -1.0f, 1.0f);
    if (d > 0.9995f)
        return SafeNormFv3(LerpFv3(x, y, t));

    if (d < -0.9995f) {
        float3 Axis = CrossFv3(x, float3{0.0f, 0.0f, 1.0f});
        if (LenSqrFv3(Axis) < 1e-6f)
            Axis = CrossFv3(x, float3{0.0f, 1.0f, 0.0f});

        return RotateAboutAxis(x, Axis, (float)PI * t);
    }

    float Theta = acosf(d);
    float St = sinf(Theta);
    float Wa = sinf((1.0f - t) * Theta) / St;
    float Wb = sinf(t * Theta) / St;

    return SafeNormFv3(MulAddFv3(x, Wa, y * Wb));
}

static float
GreatCircleDistance(float3 a, float3 b)
{
    float d = ClampF32(DotFv3(SafeNormFv3(a), SafeNormFv3(b)), -1.0f, 1.0f);

    return acosf(d);
}

static float
ArcDistance(float3 a, float3 b)
{
    return GreatCircleDistance(a, b);
}

static basis
TangentFrame(float3 Direction)
{
    return BasisFromDirection(Direction);
}

static int
CubemapFaceFromDirection(float3 Dir, float* u, float* v)
{
    float3 a = AbsFv3(Dir);
    int Face;
    float Sc, tc, ma;

    if (a.x >= a.y && a.x >= a.z) {
        ma = a.x;

        if (Dir.x >= 0.0f) {
            Face = 0;
            Sc = -Dir.z;
            tc = -Dir.y;
        } else {
            Face = 1;
            Sc = Dir.z;
            tc = -Dir.y;
        }
    } else if (a.y >= a.z) {
        ma = a.y;

        if (Dir.y >= 0.0f) {
            Face = 2;
            Sc = Dir.x;
            tc = Dir.z;
        } else {
            Face = 3;
            Sc = Dir.x;
            tc = -Dir.z;
        }
    } else {
        ma = a.z;

        if (Dir.z >= 0.0f) {
            Face = 4;
            Sc = Dir.x;
            tc = -Dir.y;
        } else {
            Face = 5;
            Sc = -Dir.x;
            tc = -Dir.y;
        }
    }

    if (ma <= 0.0f)
        ma = 1.0f;

    *u = MulAdd32(Sc / ma, 0.5f, 0.5f);
    *v = MulAdd32(tc / ma, 0.5f, 0.5f);

    return Face;
}

static float3
CubemapDirectionFromFaceUv(int Face, float u, float v)
{
    float Sc = MulAdd32(u, 2.0f, -1.0f);
    float Tc = MulAdd32(v, 2.0f, -1.0f);

    switch (Face) {
    case 0: {
        return SafeNormFv3(float3{1.0f, -Tc, -Sc});
    } break;

    case 1: {
        return SafeNormFv3(float3{-1.0f, -Tc, Sc});
    } break;

    case 2: {
        return SafeNormFv3(float3{Sc, 1.0f, Tc});
    } break;

    case 3: {
        return SafeNormFv3(float3{Sc, -1.0f, -Tc});
    } break;

    case 4: {
        return SafeNormFv3(float3{Sc, -Tc, 1.0f});
    } break;

    default: {
        return SafeNormFv3(float3{-Sc, -Tc, -1.0f});
    } break;
    }
}

static float
AngularSize(float Radius, float Distance)
{
    if (Distance <= 0.0f)
        return (float)PI;

    return 2.0f * asinf(ClampF32(Radius / Distance, -1.0f, 1.0f));
}
