#include "system_load_layout.hlsli"

struct SystemLoadDraw
{
    float2 outputSize;
    float2 origin;
    float scale;
    float columnWidth;
    float gap;
    float pressureHeight;
    float pressureGap;
    float height;
    uint head;
};

ConstantBuffer<SystemLoadDraw> draw : register(b2, space0);

struct PSInput
{
    float4 position : SV_Position;
    float height : TEXCOORD0;
    nointerpolation float3 values : TEXCOORD1;
    nointerpolation uint graph : TEXCOORD2;
};
