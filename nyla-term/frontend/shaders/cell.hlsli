struct DrawData
{
    float2 outputSize;
    float2 cellSize;
    uint atlas;
    uint samplerIndex;
    uint colorAtlas;
    uint glyphs;
    float baseline;
    uint padding;
    float scrollOffset;
    float viewRows;
};

ConstantBuffer<DrawData> draw : register(b2, space0);
Texture2D textures[] : register(t0, space1);
