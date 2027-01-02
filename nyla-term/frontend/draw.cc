#define DRAW_CELL_FIXED (1u << 23)
#define DRAW_KIND_RULE CellKind_Count

static_assert((uint32_t)CellStyle_Bold == Attr_Bold && (uint32_t)CellStyle_Underline == Attr_Underline &&
              (uint32_t)CellStyle_Dim == Attr_Dim && (uint32_t)CellStyle_Italic == Attr_Italic &&
              (uint32_t)CellStyle_Strike == Attr_Strike && (uint32_t)CellStyle_Wide == Attr_Wide);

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
DrawInstances(frontend* App, rhi_cmdlist Cmd, redraw_frame* F, uint32_t Begin, uint32_t End)
{
    if (Begin >= End)
        return;

    frontend_renderer* Renderer = &App->Renderer;
    RhiSetDrawConstant(Cmd, BYTEVIEW(&F->Draw));
    RhiCmdBindGraphicsPipeline(Cmd, Renderer->Pipeline);

    uint64_t Offset = (uint64_t)Begin * sizeof(cell_instance);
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

    uint64_t Offset = (uint64_t)F->ScrollbarFirst * sizeof(cell_instance);
    RhiCmdBindVertexBuffers(&App->Scratch, Cmd, 0, &Renderer->Instances, 1, &Offset);
    RhiCmdDraw(Cmd, 6, F->Count - F->ScrollbarFirst, 0, 0);
}

static void
DrawFrame(frontend* App, rhi_cmdlist Cmd, redraw_frame* F)
{
    DrawInstances(App, Cmd, F, F->First, F->ScrollbarFirst);
    DrawScrollbar(App, Cmd, F);
}
