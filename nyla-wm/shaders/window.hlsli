struct WindowDraw
{
    float4 dst;
    float4 uvRect;
    float2 outputSize;
    uint textureIndex;
    uint samplerIndex;
    uint opaque;
    uint taps;
};

ConstantBuffer<WindowDraw> draw : register(b2, space0);

struct PSInput
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};
