#include "system_load.hlsli"

struct VSInput
{
    float4 a : POSITION;
    float4 b : TEXCOORD;
    float4 c : NORMAL;
    float4 d : COLOR;
};

float2
Snap(float2 value)
{
    return floor(value * draw.scale + 0.5);
}

PSInput
main(VSInput input, uint vertex : SV_VertexID, uint instance : SV_InstanceID)
{
    float2 corners[6] = {float2(0, 0), float2(1, 0), float2(1, 1), float2(0, 0), float2(1, 1), float2(0, 1)};
    float2 corner = corners[vertex % 6];
    uint quad = vertex / 6;
    bool pressure = quad >= SYSTEM_LOAD_GRAPHS;
    uint graph = pressure ? quad - SYSTEM_LOAD_GRAPHS : quad;
    uint column = (instance + SYSTEM_LOAD_HISTORY - draw.head) % SYSTEM_LOAD_HISTORY;
    float graphHeight = draw.height - draw.pressureHeight - draw.pressureGap;
    float top = pressure ? draw.height - draw.pressureHeight : 0;
    float bottom = !pressure && graph < SYSTEM_LOAD_PRESSURES ? graphHeight : draw.height;
    float x = graph * (SYSTEM_LOAD_HISTORY * draw.columnWidth + draw.gap) + (column + corner.x) * draw.columnWidth;
    float2 logical = draw.origin + float2(x, lerp(top, bottom, corner.y));

    float3 values = input.a.xyz;
    if (pressure) {
        float pressures[SYSTEM_LOAD_PRESSURES * 2] = {input.c.x, input.c.y, input.c.z, input.c.w, input.d.x, input.d.y};
        values = float3(pressures[graph * 2], pressures[graph * 2 + 1], 0);
    } else if (graph == 1) {
        values = float3(input.a.w, input.b.x, 0);
    } else if (graph == 2) {
        values = float3(input.b.y, input.b.z, 0);
    } else if (graph == 3) {
        values = float3(input.d.zw, 0);
    }

    PSInput output;
    output.position = float4(Snap(logical) / draw.outputSize * float2(2, -2) + float2(-1, 1), 0, 1);
    output.height = 1 - corner.y;
    output.values = values;
    output.graph = quad;

    return output;
}
