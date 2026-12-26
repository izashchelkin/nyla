#include "scrollbar.hlsli"

float
CapsuleCoverage(float2 offset, float2 size)
{
    float radius = min(size.x, size.y) * 0.5;
    float2 distance = abs(offset - size * 0.5) - (size * 0.5 - radius);
    float edge = length(max(distance, 0)) + min(max(distance.x, distance.y), 0) - radius;

    return saturate(0.5 - edge);
}

float4
main(float4 position : SV_Position, float2 offset : TEXCOORD, nointerpolation float2 size : TEXCOORD1,
     nointerpolation float4 color : COLOR) : SV_Target
{
    float coverage = CapsuleCoverage(offset, size);

    return float4(color.rgb, color.a * coverage);
}
