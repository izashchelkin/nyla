#include "cell.hlsli"

SamplerState samplers[] : register(s0, space2);

struct Input
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD;
    nointerpolation float4 color : COLOR;
    nointerpolation uint textured : TEXCOORD1;
};
#if defined(LCD_RENDERING)
struct Output
{
#if defined(SPIRV)
    [[vk::location(0)]] [[vk::index(0)]]
#endif
    float4 color : SV_Target0;
#if defined(SPIRV)
    [[vk::location(0)]] [[vk::index(1)]]
#endif
    float4 coverage : SV_Target1;
};

Output
main(Input input)
{
    Output result;
    [branch]
    if (!input.textured) {
        result.color = input.color;
        result.coverage = input.color.aaaa;
        return result;
    }

    if (input.color.a < 0) {
        float4 color = textures[draw.colorAtlas].SampleLevel(samplers[draw.samplerIndex], input.uv, 0);
        result.color = float4(color.rgb * input.color.rgb, color.a);
        result.coverage = color.aaaa;
    } else {
        float4 coverage = textures[draw.atlas].SampleLevel(samplers[draw.samplerIndex], input.uv, 0) * input.color.a;
        result.color = float4(input.color.rgb, coverage.a);
        result.coverage = coverage;
    }

    return result;
}
#else
float4
main(Input input)
    : SV_Target
{
    [branch]
    if (!input.textured)
        return input.color;

    if (input.color.a < 0) {
        float4 color = textures[draw.colorAtlas].SampleLevel(samplers[draw.samplerIndex], input.uv, 0);
        return float4(color.rgb * input.color.rgb, color.a);
    }

    float coverage = textures[draw.atlas].SampleLevel(samplers[draw.samplerIndex], input.uv, 0).r;
    return float4(input.color.rgb, input.color.a * coverage);
}
#endif
