struct ui_pack_font
{
    uint32_t  Scale120;
    uint32_t  LcdOrder;
    alloc*    Scratch;
    text_font Text;
    ui_font   Font;
};

static ui_loaded_glyph
UiPackFontLoad(void* Context, uint32_t Codepoint)
{
    ui_pack_font* Font = (ui_pack_font*)Context;
    text_font* Text = &Font->Text;
    font_glyph* Glyph = FontGlyph(Text, Font->Scratch, Codepoint, 0);
    float Scale = (float)Font->Scale120 / 120;
    float4 Rect = Glyph->Rect;
    float4 UV = Glyph->UV;
    bool Color = Glyph->ColorSlot != 0;

    ui_loaded_glyph Result{};
    Result.Glyph.UV0 = float2{UV.x, UV.y};
    Result.Glyph.UV1 = float2{UV.z, UV.w};
    Result.Glyph.Offset = float2{Rect.x / Scale, Rect.y / Scale};
    Result.Glyph.Size = float2{Rect.z / Scale, Rect.w / Scale};
    Result.Glyph.Advance = Font->Font.CellAdvance;
    Result.Mode = Color ? UiFont_Color : Text->LcdOrder ? UiFont_Lcd : UiFont_Coverage;
    Result.TextureIndex = RhiGetSampledTextureIndex(Color ? Text->ColorView : Text->View);

    return Result;
}

static void
UiPackFontBuild(ui_pack_font* Font, alloc* Scratch, uint32_t Scale120, uint32_t LcdOrder)
{
    Font->Scale120 = Scale120;
    Font->LcdOrder = LcdOrder;
    Font->Scratch = Scratch;
    uint32_t Dpi = 96 * Scale120 / 120;
    bool Opened = LcdOrder && FontOpen(&Font->Text, Scratch, "go-mono-11pt", Dpi, LcdOrder);
    if (!Opened)
        Opened = FontOpen(&Font->Text, Scratch, "go-mono-11pt", Dpi, FONT_LCD_NONE);

    if (!Opened)
        return;

    FontInit(&Font->Text, Scratch, 32);

    float Scale = (float)Scale120 / 120;
    Font->Font = ui_font{};
    Font->Font.LineHeight = Font->Text.CellHeight / Scale;
    Font->Font.CellAdvance = Font->Text.CellWidth / Scale;
    Font->Font.Load = UiPackFontLoad;
    Font->Font.LoadContext = Font;
}

static bool
UiPackFontUpload(ui_pack_font* Font, rhi_cmdlist Cmd)
{
    text_font* Text = &Font->Text;
    if (!Text->Texture)
        return false;

    FontUpload(Text, Cmd);
    bool Deferred = Text->LoadDeferred;
    Text->LoadDeferred = false;
    ++Text->Frame;

    return Deferred;
}
