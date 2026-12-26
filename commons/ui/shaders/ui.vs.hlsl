struct UiDraw
{
    float4x4 Projection;
    uint textureIndex;
    uint samplerIndex;
    float2 pad;
};

ConstantBuffer<UiDraw> draw : register(b2, space0);

struct VSInput
{
    float2 position : POSITION;
    float2 uv : TEXCOORD;
    uint color : COLOR;
    float4 rect : RECT;
    float4 shape : SHAPE;
};

struct VSOutput
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
    float4 rect : TEXCOORD1;
    float4 shape : TEXCOORD2;
    float2 local : TEXCOORD3;
};

float3
SrgbToLinear(float3 c)
{
    return lerp(pow((c + 0.055f) / 1.055f, 2.4f), c / 12.92f, step(c, 0.04045f));
}

VSOutput
main(VSInput input)
{
    uint4 bytes = uint4(input.color, input.color >> 8, input.color >> 16, input.color >> 24) & 0xFF;
    float4 color = float4(bytes) / 255.0f;

    VSOutput output;

    output.position = mul(draw.Projection, float4(input.position, 0.0f, 1.0f));
    output.uv = input.uv;
    output.color = float4(SrgbToLinear(color.rgb), color.a);
    output.rect = input.rect;
    output.shape = input.shape;
    output.local = input.position;

    return output;
}
