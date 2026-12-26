struct UiDraw
{
    float4x4 Projection;
    uint textureIndex;
    uint samplerIndex;
    float2 pad;
};

ConstantBuffer<UiDraw> draw : register(b2, space0);

Texture2D textures[] : register(t0, space1);
SamplerState samplers[] : register(s0, space2);

struct PSInput
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
    float4 rect : TEXCOORD1;
    float4 shape : TEXCOORD2;
    float2 local : TEXCOORD3;
};

struct PSOutput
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

float4
Shade(PSInput input)
{
    Texture2D texture = textures[NonUniformResourceIndex((uint)input.shape.w)];
    SamplerState samplerState = samplers[NonUniformResourceIndex(draw.samplerIndex)];

    float mode = input.shape.z;
    float4 color = input.color;

    if (mode > 4.5f) {
        float2 pa = input.local - input.rect.xy;
        float2 ba = input.rect.zw - input.rect.xy;
        float h = saturate(dot(pa, ba) / max(dot(ba, ba), 0.0001f));
        float segment = length(pa - ba * h) - input.shape.x;
        color.a *= saturate(0.5f - segment / max(fwidth(segment), 0.0001f));

        return color;
    }

    if (mode > 3.5f) {
        color.a *= texture.Sample(samplerState, input.uv).r;

        return color;
    }

    if (mode > 2.5f)
        return color;

    if (mode > 1.5f) {
        color *= texture.Sample(samplerState, input.uv);

        return color;
    }

    float dist;

    if (mode > 0.5f) {
        float range = 6.0f;
        dist = (texture.Sample(samplerState, input.uv).r - 0.5f) * (2.0f * range);
    } else {
        float radius = min(input.shape.x, min(input.rect.z, input.rect.w));
        float2 d = abs(input.local - input.rect.xy) - input.rect.zw + radius;
        dist = length(max(d, 0.0f)) + min(max(d.x, d.y), 0.0f) - radius;

        if (input.shape.y > 0.0f)
            dist = abs(dist + input.shape.y * 0.5f) - input.shape.y * 0.5f;
    }

    float width = max(fwidth(dist), 0.0001f);
    color.a *= saturate(0.5f - dist / width);

    return color;
}

PSOutput
main(PSInput input)
{
    PSOutput output;

    if (input.shape.z > 5.5f) {
        Texture2D texture = textures[NonUniformResourceIndex((uint)input.shape.w)];
        SamplerState samplerState = samplers[NonUniformResourceIndex(draw.samplerIndex)];
        float4 coverage = texture.Sample(samplerState, input.uv);

        if (input.shape.z > 6.5f)
            coverage = dot(coverage.rgb, 1.0f / 3.0f).xxxx;

        output.coverage = coverage * input.color.a;
        output.color = float4(input.color.rgb, output.coverage.a);

        return output;
    }

    output.color = Shade(input);
    output.coverage = output.color.aaaa;

    return output;
}
