struct CellDraw
{
    float2 outputSize;
    float2 cellSize;
    uint atlas;
    uint samplerIndex;
    uint colorAtlas;
    uint glyphs;
    float baseline;
    uint padding;
    float2 origin;
};

struct CellPixel
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD;
    nointerpolation float4 color : COLOR;
    nointerpolation uint textured : TEXCOORD1;
};

Texture2D textures[] : register(t0, space1);
