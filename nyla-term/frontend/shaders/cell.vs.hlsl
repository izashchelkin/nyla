#include "../../../commons/cells/shaders/cell_shape.hlsli"

struct DrawData
{
    CellDraw cells;
    float scrollOffset;
    float viewRows;
};

ConstantBuffer<DrawData> draw : register(b2, space0);

CellPixel
main(uint3 cellGlyphColor : POSITION, uint vertex : SV_VertexID)
{
    CellDraw cells = draw.cells;
    CellShape shape = CellShapeOf(cells, cellGlyphColor.xy);
    if (shape.type == 11) {
        float thickness = min(cells.cellSize.y, shape.glyph & 255);
        shape.rect = float4(-cells.origin.x, (shape.glyph & 256) ? cells.cellSize.y - thickness : 0, cells.outputSize.x, thickness);
    }

    float2 corner = CellCorner(vertex);
    float2 position = shape.origin + shape.rect.xy + corner * shape.rect.zw;
    if (!(cellGlyphColor.x & (1u << 23))) {
        float top = cells.origin.y + cells.cellSize.y;
        float bottom = top + draw.viewRows * cells.cellSize.y;
        position.y += draw.scrollOffset;
        float clipped = clamp(position.y, top, bottom);
        corner.y += (clipped - position.y) / max(shape.rect.w, 1);
        position.y = clipped;
    }

    return CellVertex(cells, shape, position, corner, cellGlyphColor.z);
}
