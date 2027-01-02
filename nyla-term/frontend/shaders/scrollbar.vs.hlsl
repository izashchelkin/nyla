#include "../../../commons/cells/shaders/color.hlsli"

#include "scrollbar.hlsli"

struct Output
{
    float4 position : SV_Position;
    float2 offset : TEXCOORD;
    nointerpolation float2 size : TEXCOORD1;
    nointerpolation float4 color : COLOR;
};

struct Input
{
    uint3 rectColor : POSITION;
};

Output
main(Input input, uint vertex : SV_VertexID, uint instance : SV_InstanceID)
{
    float2 corner = float2((0x16u >> vertex) & 1, (0x34u >> vertex) & 1);
    float2 size = float2(draw.size.x, (float)input.rectColor.y);
    if (instance >= 2)
        size.x = draw.markerWidth - (instance & 1) * 2 * draw.scale;

    float2 offset = corner * (size + 2) - 1;
    Output result;
    result.position = float4((draw.origin + float2((draw.size.x - size.x) * 0.5, (float)input.rectColor.x) + offset) / draw.outputSize * float2(2, -2) + float2(-1, 1), 0, 1);
    result.offset = offset;
    result.size = size;
    result.color = DrawColor(input.rectColor.z);

    return result;
}
