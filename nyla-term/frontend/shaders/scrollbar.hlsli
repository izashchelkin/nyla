struct DrawData
{
    float2 outputSize;
    float2 origin;
    float2 size;
    float markerWidth;
    float scale;
};

ConstantBuffer<DrawData> draw : register(b2, space0);
