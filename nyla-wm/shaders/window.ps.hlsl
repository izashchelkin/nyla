#include "window.hlsli"
#include "srgb.hlsli"

Texture2D textures[] : register(t0, space1);
SamplerState samplers[] : register(s0, space2);

float4
main(PSInput input)
    : SV_Target
{
    float2 step = float2(ddx(input.uv).x, ddy(input.uv).y);
    float3 light = 0;
    float alpha = 0;

    for (uint y = 0; y < draw.taps; ++y) {
        for (uint x = 0; x < draw.taps; ++x) {
            float2 offset = (float2(x, y) + 0.5) / draw.taps - 0.5;
            float4 texel = textures[draw.textureIndex].SampleLevel(samplers[draw.samplerIndex], input.uv + offset * step, 0);
            if (draw.opaque)
                texel.a = 1;

            if (texel.a > 0) {
                light += SrgbToLinear(saturate(texel.rgb / texel.a)) * texel.a;
                alpha += texel.a;
            }
        }
    }

    if (alpha <= 0)
        return 0;

    return float4(light / alpha, alpha / (draw.taps * draw.taps));
}
