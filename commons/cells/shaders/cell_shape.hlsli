#include "cell.hlsli"
#include "color.hlsli"

struct CellShape
{
    uint type;
    uint glyph;
    float2 origin;
    float4 rect;
    float4 uv;
};

float2
CellCorner(uint vertex)
{
    return float2((0x16u >> vertex) & 1, (0x34u >> vertex) & 1);
}

CellShape
CellShapeOf(CellDraw draw, uint2 packed)
{
    uint col = packed.x & 1023;
    uint row = (packed.x >> 10) & 1023;
    uint type = (packed.y >> 12) & 15;
    uint glyph = packed.y & 4095;
    float4 rect = float4(0, 0, draw.cellSize);
    float4 uv = 0;

    if (type >= 1 && type <= 3) {
        int2 at = int2(glyph % 1024, glyph / 1024 * 2);
        rect = textures[draw.glyphs].Load(int3(at, 0));
        uv = textures[draw.glyphs].Load(int3(at.x, at.y + 1, 0));
        rect.x += draw.cellSize.x * (type - 1);
    } else if (type == 0) {
        rect.z *= packed.y >> 16;
    } else if (type == 4) {
        rect = float4(0, min(draw.cellSize.y - 1, draw.baseline + 1), draw.cellSize.x, 1);
    } else if (type == 5) {
        rect = float4(0, floor(draw.cellSize.y / 2), draw.cellSize.x, 1);
    } else if (type == 7) {
        rect = float4(0, max(0, draw.cellSize.y - 2), draw.cellSize.x, min(2, draw.cellSize.y));
    } else if (type == 8) {
        rect.z = min(2, draw.cellSize.x);
    } else if (type == 9) {
        float2 begin = floor(draw.cellSize * float2(glyph & 7, (glyph >> 3) & 7) / 8);
        float2 end = floor(draw.cellSize * float2(((glyph >> 6) & 7) + 1, ((glyph >> 9) & 7) + 1) / 8);
        rect = float4(begin, end - begin);
    } else if (type == 10) {
        float thickness = min(min(draw.cellSize.x, draw.cellSize.y),
                              max(1, floor(draw.cellSize.x / 8)) * ((glyph & 16) ? 2 : 1));
        float2 center = floor((draw.cellSize - thickness) / 2);
        if (glyph & 32) {
            float begin = (glyph & 4) ? 0 : center.y;
            float end = (glyph & 8) ? draw.cellSize.y : center.y + thickness;
            rect = float4(center.x, begin, thickness, end - begin);
        } else {
            float begin = (glyph & 1) ? 0 : center.x;
            float end = (glyph & 2) ? draw.cellSize.x : center.x + thickness;
            rect = float4(begin, center.y, end - begin, thickness);
        }
    }

    CellShape shape;
    shape.type = type;
    shape.glyph = glyph;
    shape.origin = draw.origin + float2(col, row) * draw.cellSize;
    shape.rect = rect;
    shape.uv = uv;

    return shape;
}

CellPixel
CellVertex(CellDraw draw, CellShape shape, float2 position, float2 corner, uint color)
{
    CellPixel result;
    result.position = float4(position / draw.outputSize * float2(2, -2) + float2(-1, 1), 0, 1);
    result.uv = lerp(shape.uv.xy, shape.uv.zw, corner);
    result.color = DrawColor(color);
    result.textured = shape.type >= 1 && shape.type <= 3;

    return result;
}
