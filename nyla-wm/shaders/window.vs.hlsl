#include "window.hlsli"

PSInput
main(uint id : SV_VertexID)
{
    float2 corners[6] = {float2(0, 0), float2(1, 0), float2(1, 1), float2(0, 0), float2(1, 1), float2(0, 1)};
    float2 corner = corners[id];
    float2 pixel = draw.dst.xy + corner * draw.dst.zw;

    PSInput output;
    output.uv = lerp(draw.uvRect.xy, draw.uvRect.zw, corner);
    output.position = float4(pixel / draw.outputSize * float2(2, -2) + float2(-1, 1), 0, 1);

    return output;
}
