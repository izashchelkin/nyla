#define CELL_DRAW_DIM (1u << 24)
#define CELL_DRAW_GLYPH (1u << 25)
#define CELL_DRAW_CURSOR (1u << 26)

enum cell_kind : uint32_t
{
    CellKind_Background,
    CellKind_Glyph,
    CellKind_Combining,
    CellKind_CombiningWide,
    CellKind_Underline,
    CellKind_Strike,
    CellKind_CursorBlock,
    CellKind_CursorUnderline,
    CellKind_CursorBar,
    CellKind_Block,
    CellKind_Box,
    CellKind_Count,
};

enum cell_style : uint32_t
{
    CellStyle_Bold      = 1u << 0,
    CellStyle_Underline = 1u << 1,
    CellStyle_Dim       = 1u << 3,
    CellStyle_Italic    = 1u << 4,
    CellStyle_Strike    = 1u << 5,
    CellStyle_Wide      = 1u << 6,
};

struct cell_instance
{
    uint32_t Cell;
    uint32_t Glyph;
    uint32_t Color;
};

struct cell_draw
{
    float2   OutputSize;
    float2   CellSize;
    uint32_t Atlas;
    uint32_t Sampler;
    uint32_t ColorAtlas;
    uint32_t Glyphs;
    float    Baseline;
    uint32_t Padding;
    float2   Origin;
};

static float3
LinearRgb(uint32_t Rgb)
{
    float Linear[3];
    for (uint32_t i = 0; i < COUNT(Linear); ++i) {
        float V = ((Rgb >> (16 - i * 8)) & 255) / 255.0f;
        Linear[i] = V <= 0.04045f ? V / 12.92f : powf((V + 0.055f) / 1.055f, 2.4f);
    }

    return float3{Linear[0], Linear[1], Linear[2]};
}

static void
CellInstance(cell_instance* Out, uint32_t Col, uint32_t Row, uint32_t Glyph, uint32_t Color)
{
    Out->Cell = Col | (Row << 10);
    Out->Glyph = Glyph;
    Out->Color = Color;
}

static void
CellBlockRect(cell_instance* Out, uint32_t Col, uint32_t Row, uint32_t Left, uint32_t Top, uint32_t Right,
              uint32_t Bottom, uint32_t Color)
{
    uint32_t Rect = Left | (Top << 3) | ((Right - 1) << 6) | ((Bottom - 1) << 9);
    CellInstance(Out, Col, Row, (CellKind_Block << 12) | Rect, Color);
}

static uint32_t
CellBox(cell_instance* Out, uint32_t Col, uint32_t Row, uint32_t Codepoint, uint32_t Color)
{
    uint32_t Shape;

    switch (Codepoint) {
    case 0x2500: {
        Shape = 3;
    } break;

    case 0x2501: {
        Shape = 3 | 16;
    } break;

    case 0x2502: {
        Shape = 12;
    } break;

    case 0x2503: {
        Shape = 12 | 16;
    } break;

    case 0x250c: {
        Shape = 10;
    } break;

    case 0x250f: {
        Shape = 10 | 16;
    } break;

    case 0x2510: {
        Shape = 9;
    } break;

    case 0x2513: {
        Shape = 9 | 16;
    } break;

    case 0x2514: {
        Shape = 6;
    } break;

    case 0x2517: {
        Shape = 6 | 16;
    } break;

    case 0x2518: {
        Shape = 5;
    } break;

    case 0x251b: {
        Shape = 5 | 16;
    } break;

    case 0x251c: {
        Shape = 14;
    } break;

    case 0x2523: {
        Shape = 14 | 16;
    } break;

    case 0x2524: {
        Shape = 13;
    } break;

    case 0x252b: {
        Shape = 13 | 16;
    } break;

    case 0x252c: {
        Shape = 11;
    } break;

    case 0x2533: {
        Shape = 11 | 16;
    } break;

    case 0x2534: {
        Shape = 7;
    } break;

    case 0x253b: {
        Shape = 7 | 16;
    } break;

    case 0x253c: {
        Shape = 15;
    } break;

    case 0x254b: {
        Shape = 15 | 16;
    } break;

    default: {
        return 0;
    } break;
    }

    uint32_t Count = 0;
    if (Shape & 3)
        CellInstance(Out + Count++, Col, Row, (CellKind_Box << 12) | Shape, Color);

    if (Shape & 12)
        CellInstance(Out + Count++, Col, Row, (CellKind_Box << 12) | Shape | 32, Color);

    return Count;
}

static uint32_t
CellBlock(cell_instance* Out, uint32_t Col, uint32_t Row, uint32_t Codepoint, uint32_t Color)
{
    if (Codepoint < 0x2580 || Codepoint > 0x259f || (Codepoint >= 0x2591 && Codepoint <= 0x2593))
        return 0;

    uint32_t Left = 0, Top = 0, Right = 8, Bottom = 8;
    if (Codepoint == 0x2580) {
        Bottom = 4;
    } else if (Codepoint <= 0x2588) {
        Top = 0x2588 - Codepoint;
    } else if (Codepoint <= 0x258f) {
        Right = 0x2590 - Codepoint;
    } else if (Codepoint == 0x2590) {
        Left = 4;
    } else if (Codepoint == 0x2594) {
        Bottom = 1;
    } else if (Codepoint == 0x2595) {
        Left = 7;
    } else {
        uint32_t Masks[] = {4, 8, 1, 13, 9, 7, 11, 2, 6, 14};
        uint32_t Mask = Masks[Codepoint - 0x2596], Count = 0;
        for (uint32_t Half = 0; Half < 2; ++Half) {
            uint32_t Bits = (Mask >> (Half * 2)) & 3;
            if (Bits)
                CellBlockRect(Out + Count++, Col, Row, Bits & 1 ? 0 : 4, Half * 4,
                              Bits & 2 ? 8 : 4, Half * 4 + 4, Color);
        }

        return Count;
    }

    CellBlockRect(Out, Col, Row, Left, Top, Right, Bottom, Color);
    return 1;
}

static uint32_t
CellText(text_font* Font, alloc* Scratch, cell_instance* Out, uint32_t Col, uint32_t Row, uint32_t Codepoint,
         uint32_t Combining, uint32_t Style, uint32_t Rgb)
{
    uint32_t Color = Rgb | (Style & CellStyle_Dim ? CELL_DRAW_DIM : 0u);
    uint32_t FontStyle = (Style & CellStyle_Bold ? FONT_STYLE_BOLD : 0) | (Style & CellStyle_Italic ? FONT_STYLE_ITALIC : 0);

    uint32_t Count = CellBlock(Out, Col, Row, Codepoint, Color);
    if (!Count)
        Count = CellBox(Out, Col, Row, Codepoint, Color);

    if (!Count && Codepoint > 32) {
        font_glyph* Glyph = FontGlyph(Font, Scratch, Codepoint, FontStyle);
        CellInstance(Out + Count++, Col, Row, (CellKind_Glyph << 12) | (uint32_t)(Glyph - Font->Glyphs),
                     Glyph->ColorSlot ? 0xffffffu | CELL_DRAW_GLYPH | (Color & CELL_DRAW_DIM) : Color);
    }

    if (Combining) {
        font_glyph* Glyph = FontGlyph(Font, Scratch, Combining, FontStyle);
        uint32_t Kind = Style & CellStyle_Wide ? CellKind_CombiningWide : CellKind_Combining;
        CellInstance(Out + Count++, Col, Row, (Kind << 12) | (uint32_t)(Glyph - Font->Glyphs), Color);
    }

    if (Style & CellStyle_Underline)
        CellInstance(Out + Count++, Col, Row, CellKind_Underline << 12, Color);

    if (Style & CellStyle_Strike)
        CellInstance(Out + Count++, Col, Row, CellKind_Strike << 12, Color);

    return Count;
}

static cell_draw
CellDraw(text_font* Font, uint32_t Width, uint32_t Height, float2 Origin)
{
    return cell_draw{float2{(float)Width, (float)Height},
                     float2{(float)Font->CellWidth, (float)Font->CellHeight},
                     RhiGetSampledTextureIndex(Font->View),
                     RhiGetSamplerIndex(Font->Sampler),
                     RhiGetSampledTextureIndex(Font->ColorView),
                     RhiGetSampledTextureIndex(Font->GlyphView),
                     (float)Font->Baseline,
                     0,
                     Origin};
}

static rhi_shader
CellPixelShader(bool Lcd)
{
    return RhiCreateShader(Shader_Pixel, Lcd ? byteview{CellLcdPixelCode, sizeof(CellLcdPixelCode)}
                                             : byteview{CellPixelCode, sizeof(CellPixelCode)});
}

static rhi_graphics_pipeline
CellPipeline(alloc* Scratch, const char* Name, rhi_shader Vertex, rhi_shader Pixel, bool Lcd)
{
    static_assert(sizeof(cell_instance) == 12);

    rhi_vertex_binding_desc Binding{0, sizeof(cell_instance), PerInstance};
    rhi_vertex_attribute_desc Attribute{0, "POSITION"_s, R32G32B32Uint, offsetof(cell_instance, Cell)};
    rhi_texture_format Format = B8G8R8A8_sRGB;

    return RhiCreateGraphicsPipeline(Scratch, Name, Vertex, Pixel, &Binding, 1, &Attribute, 1, &Format, 1,
                                     Lcd ? Pipeline_DualSourceBlend : (rhi_pipeline_flags)0, TextureFormatNone);
}
