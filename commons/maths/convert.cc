static float2
Iv2ToFv2(int2 v)
{
    return float2{(float)v.x, (float)v.y};
}

static int2
Fv2ToIv2(float2 v)
{
    return int2{(int32_t)v.x, (int32_t)v.y};
}

static float3
Iv3ToFv3(int3 v)
{
    return float3{(float)v.x, (float)v.y, (float)v.z};
}

static int3
Fv3ToIv3(float3 v)
{
    return int3{(int32_t)v.x, (int32_t)v.y, (int32_t)v.z};
}

static float4
Iv4ToFv4(int4 v)
{
    return float4{(float)v.x, (float)v.y, (float)v.z, (float)v.w};
}

static int4
Fv4ToIv4(float4 v)
{
    return int4{(int32_t)v.x, (int32_t)v.y, (int32_t)v.z, (int32_t)v.w};
}

static float2
Uv2ToFv2(uint2 v)
{
    return float2{(float)v.x, (float)v.y};
}

static uint2
Fv2ToUv2(float2 v)
{
    return uint2{(uint32_t)v.x, (uint32_t)v.y};
}

static float3
Uv3ToFv3(uint3 v)
{
    return float3{(float)v.x, (float)v.y, (float)v.z};
}

static uint3
Fv3ToUv3(float3 v)
{
    return uint3{(uint32_t)v.x, (uint32_t)v.y, (uint32_t)v.z};
}

static float4
Uv4ToFv4(uint4 v)
{
    return float4{(float)v.x, (float)v.y, (float)v.z, (float)v.w};
}

static uint4
Fv4ToUv4(float4 v)
{
    return uint4{(uint32_t)v.x, (uint32_t)v.y, (uint32_t)v.z, (uint32_t)v.w};
}

static float2
Dv2ToFv2(double2 v)
{
    return float2{(float)v.x, (float)v.y};
}

static double2
Fv2ToDv2(float2 v)
{
    return double2{(double)v.x, (double)v.y};
}

static float3
Dv3ToFv3(double3 v)
{
    return float3{(float)v.x, (float)v.y, (float)v.z};
}

static double3
Fv3ToDv3(float3 v)
{
    return double3{(double)v.x, (double)v.y, (double)v.z};
}

static float4
Dv4ToFv4(double4 v)
{
    return float4{(float)v.x, (float)v.y, (float)v.z, (float)v.w};
}

static double4
Fv4ToDv4(float4 v)
{
    return double4{(double)v.x, (double)v.y, (double)v.z, (double)v.w};
}

static double2
Iv2ToDv2(int2 v)
{
    return double2{(double)v.x, (double)v.y};
}

static int2
Dv2ToIv2(double2 v)
{
    return int2{(int32_t)v.x, (int32_t)v.y};
}

static double3
Iv3ToDv3(int3 v)
{
    return double3{(double)v.x, (double)v.y, (double)v.z};
}

static int3
Dv3ToIv3(double3 v)
{
    return int3{(int32_t)v.x, (int32_t)v.y, (int32_t)v.z};
}

static double4
Iv4ToDv4(int4 v)
{
    return double4{(double)v.x, (double)v.y, (double)v.z, (double)v.w};
}

static int4
Dv4ToIv4(double4 v)
{
    return int4{(int32_t)v.x, (int32_t)v.y, (int32_t)v.z, (int32_t)v.w};
}
