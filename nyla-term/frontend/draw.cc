#define DRAW_CELL_FIXED (1u << 23)
#define DRAW_COLOR_DIM (1u << 24)
#define DRAW_COLOR_GLYPH (1u << 25)
#define DRAW_COLOR_CURSOR (1u << 26)

static uint32_t
UiPixels(frontend_renderer* Renderer, uint32_t Pixels)
{
    return (Pixels * Renderer->UiScale + 50) / 100;
}

static uint32_t
ContentPadding(frontend_renderer* Renderer)
{
    return UiPixels(Renderer, 4);
}

static uint32_t
MixRgb(uint32_t A, uint32_t B, uint32_t Weight)
{
    uint32_t Out = 0;
    for (uint32_t Shift = 0; Shift < 24; Shift += 8)
        Out |= ((((A >> Shift) & 255) * (256 - Weight) + ((B >> Shift) & 255) * Weight) >> 8) << Shift;

    return Out;
}

static void
Instance(instance* Out, uint32_t Col, uint32_t Row, uint32_t Glyph, uint32_t Color)
{
    Out->Cell = Col | (Row << 10);
    Out->Glyph = Glyph;
    Out->Color = Color;
}

static void
BlockRect(instance* Out, uint32_t Col, uint32_t Row, uint32_t Left, uint32_t Top, uint32_t Right,
                  uint32_t Bottom, uint32_t Color)
{
    uint32_t Rect = Left | (Top << 3) | ((Right - 1) << 6) | ((Bottom - 1) << 9);
    Instance(Out, Col, Row, (Instance_Block << 12) | Rect, Color);
}

static uint32_t
BoxInstances(instance* Out, uint32_t Col, uint32_t Row, uint32_t Codepoint, uint32_t Color)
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
        Instance(Out + Count++, Col, Row, (Instance_Box << 12) | Shape, Color);

    if (Shape & 12)
        Instance(Out + Count++, Col, Row, (Instance_Box << 12) | Shape | 32, Color);

    return Count;
}

static uint32_t
BlockInstances(instance* Out, uint32_t Col, uint32_t Row, uint32_t Codepoint, uint32_t Color)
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
                BlockRect(Out + Count++, Col, Row, Bits & 1 ? 0 : 4, Half * 4,
                                  Bits & 2 ? 8 : 4, Half * 4 + 4, Color);
        }

        return Count;
    }

    BlockRect(Out, Col, Row, Left, Top, Right, Bottom, Color);
    return 1;
}

static uint32_t
CellInstances(text_font* Font, alloc* Scratch, instance* Instances,
                      uint32_t Col, uint32_t Row, decoded_cell Cell, uint32_t Fg)
{
    uint32_t Count = 0;

    if (Cell.Attrs & Attr_Invisible)
        return 0;

    uint32_t TextColor = Fg | (Cell.Attrs & Attr_Dim ? DRAW_COLOR_DIM : 0u);
    uint32_t Primitives = BlockInstances(Instances + Count, Col, Row, Cell.Codepoint, TextColor);
    if (!Primitives)
        Primitives = BoxInstances(Instances + Count, Col, Row, Cell.Codepoint, TextColor);

    uint32_t Style = (Cell.Attrs & Attr_Bold ? FONT_STYLE_BOLD : 0) |
                     (Cell.Attrs & Attr_Italic ? FONT_STYLE_ITALIC : 0);

    Count += Primitives;
    if (!Primitives && Cell.Codepoint > 32) {
        font_glyph* Glyph = FontGlyph(Font, Scratch, Cell.Codepoint, Style);
        Instance(Instances + Count++, Col, Row,
                         (Instance_Glyph << 12) | (uint32_t)(Glyph - Font->Glyphs),
                         Glyph->ColorSlot ? CELL_RGB_MASK | DRAW_COLOR_GLYPH | (TextColor & DRAW_COLOR_DIM) : TextColor);
    }

    if (Cell.Attrs & Attr_Underline) {
        Instance(Instances + Count++, Col, Row, Instance_Underline << 12, TextColor);
    }

    if (Cell.Attrs & Attr_Strike) {
        Instance(Instances + Count++, Col, Row, Instance_Strike << 12, TextColor);
    }

    return Count;
}

static void
DrawInstances(frontend* App, rhi_cmdlist Cmd, redraw_frame* F, uint32_t Begin, uint32_t End)
{
    if (Begin >= End)
        return;

    frontend_renderer* Renderer = &App->Renderer;
    RhiSetDrawConstant(Cmd, BYTEVIEW(&F->Draw));
    RhiCmdBindGraphicsPipeline(Cmd, Renderer->Pipeline);

    uint64_t Offset = (uint64_t)Begin * sizeof(instance);
    RhiCmdBindVertexBuffers(&App->Scratch, Cmd, 0, &Renderer->Instances, 1, &Offset);
    RhiCmdDraw(Cmd, 6, End - Begin, 0, 0);
}

static void
DrawScrollbar(frontend* App, rhi_cmdlist Cmd, redraw_frame* F)
{
    if (F->Count <= F->ScrollbarFirst)
        return;

    frontend_renderer* Renderer = &App->Renderer;
    RhiSetDrawConstant(Cmd, BYTEVIEW(&F->ScrollbarDraw));
    RhiCmdBindGraphicsPipeline(Cmd, Renderer->ScrollbarPipeline);

    uint64_t Offset = (uint64_t)F->ScrollbarFirst * sizeof(instance);
    RhiCmdBindVertexBuffers(&App->Scratch, Cmd, 0, &Renderer->Instances, 1, &Offset);
    RhiCmdDraw(Cmd, 6, F->Count - F->ScrollbarFirst, 0, 0);
}

static void
DrawFrame(frontend* App, rhi_cmdlist Cmd, redraw_frame* F)
{
    DrawInstances(App, Cmd, F, F->First, F->ScrollbarFirst);
    DrawScrollbar(App, Cmd, F);
}
