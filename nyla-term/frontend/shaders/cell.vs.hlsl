#include "color.hlsli"
#include "cell.hlsli"

struct Input
{
    uint3 cellGlyphColor : POSITION;
};

struct Output
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD;
    nointerpolation float4 color : COLOR;
    nointerpolation uint textured : TEXCOORD1;
};

Output
main(Input input, uint vertex : SV_VertexID)
{
    float2 corner = float2((0x16u >> vertex) & 1, (0x34u >> vertex) & 1);
    uint2 packed = input.cellGlyphColor.xy;
    uint col = packed.x & 1023;
    uint row = (packed.x >> 10) & 1023;
    uint type = (packed.y >> 12) & 15;
    uint glyph = packed.y & 4095;
    float4 rect = float4(0, 0, draw.cellSize);
    float4 uv = 0;

    if (type == 1) {
        int2 at = int2(glyph % 1024, glyph / 1024 * 2);
        rect = textures[draw.glyphs].Load(int3(at, 0));
        uv = textures[draw.glyphs].Load(int3(at.x, at.y + 1, 0));
    } else if (type == 0) {
        rect.z *= packed.y >> 16;
    } else if (type == 2) {
        rect = float4(0, min(draw.cellSize.y - 1, draw.baseline + 1), draw.cellSize.x, 1);
    } else if (type == 3) {
        rect = float4(0, floor(draw.cellSize.y / 2), draw.cellSize.x, 1);
    } else if (type == 5) {
        rect = float4(0, max(0, draw.cellSize.y - 2), draw.cellSize.x, min(2, draw.cellSize.y));
    } else if (type == 6) {
        rect.z = min(2, draw.cellSize.x);
    } else if (type == 7) {
        float2 begin = floor(draw.cellSize * float2(glyph & 7, (glyph >> 3) & 7) / 8);
        float2 end = floor(draw.cellSize * float2(((glyph >> 6) & 7) + 1, ((glyph >> 9) & 7) + 1) / 8);
        rect = float4(begin, end - begin);
    } else if (type == 8) {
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
    } else if (type == 9) {
        float thickness = min(draw.cellSize.y, glyph & 255);
        rect = float4(-(float)draw.padding, (glyph & 256) ? draw.cellSize.y - thickness : 0, draw.outputSize.x, thickness);
    }

    float2 p = draw.padding + float2(col, row) * draw.cellSize + rect.xy + corner * rect.zw;
    float2 sampleCorner = corner;
    if (!(packed.x & (1u << 23))) {
        float top = draw.padding + draw.cellSize.y;
        float bottom = top + draw.viewRows * draw.cellSize.y;
        p.y += draw.scrollOffset;
        float clipped = clamp(p.y, top, bottom);
        sampleCorner.y += (clipped - p.y) / max(rect.w, 1);
        p.y = clipped;
    }

    Output result;
    result.position = float4(p / draw.outputSize * float2(2, -2) + float2(-1, 1), 0, 1);
    result.uv = lerp(uv.xy, uv.zw, sampleCorner);
    result.color = DrawColor(input.cellGlyphColor.z);
    result.textured = type == 1;

    return result;
}
