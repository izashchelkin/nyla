#define FONT_LCD_NONE 0
#define FONT_LCD_RGB 1
#define FONT_LCD_BGR 2

#define FONT_STYLE_BOLD 1
#define FONT_STYLE_ITALIC 2
#define FONT_STYLE_FALLBACK 4

#define FONT_GRAYSCALE_DPI 288

static const char* FontLcdNames[] = {"grayscale", "lcd-rgb", "lcd-bgr"};
static const char* FontPackNames[] = {"grayscale", "lcd"};

struct font_probe
{
    uint32_t Lcd;
    uint32_t Dpi;
    uint8_t* Data;
    uint64_t Size;
};

static bool
FontProbeAccept(void* Context, uint8_t* Data, uint64_t Size)
{
    font_probe* Probe = (font_probe*)Context;
    glyph_pack_header* Header = (glyph_pack_header*)Data;
    if (Size < sizeof(glyph_pack_header) || Header->Magic != GLYPH_PACK_MAGIC || Header->Size != Size ||
        Header->Lcd != Probe->Lcd || Header->Dpi != Probe->Dpi)
        return false;

    Probe->Data = Data;
    Probe->Size = Size;

    return true;
}

static uint32_t
FontPackDpi(uint32_t Dpi, uint32_t Lcd)
{
    return Lcd ? Dpi : FONT_GRAYSCALE_DPI;
}

static glyph_pack_header
FontScaledHeader(glyph_pack_header* Header, uint32_t Dpi)
{
    float Ratio = (float)Dpi / Header->Dpi;
    glyph_pack_header Scaled = *Header;
    Scaled.CellWidth = (uint32_t)MaxF32(1.0f, Round32(Header->CellWidth * Ratio));
    Scaled.CellHeight = (uint32_t)MaxF32(1.0f, Round32(Header->CellHeight * Ratio));
    Scaled.Baseline = (int32_t)Round32(Header->Baseline * Ratio);
    Scaled.Dpi = Dpi;

    return Scaled;
}

static bool
FontPackAvailable(alloc* Scratch, const char* Family, uint32_t Dpi, uint32_t Lcd)
{
    DASSERT(Lcd < COUNT(FontPackNames));
    char Name[128];
    Dpi = FontPackDpi(Dpi, Lcd);
    snprintf(Name, sizeof(Name), "%s-%udpi/%s.glyphs", Family, Dpi, FontPackNames[Lcd]);
    font_probe Probe{Lcd, Dpi, nullptr, 0};
    if (!ShareFileOpen(Scratch, FONT_DIRECTORY, Name, FontProbeAccept, &Probe))
        return false;

    FileUnmap(Probe.Data, Probe.Size);

    return true;
}

static bool
FontPacksOpen(alloc* Scratch, glyph_pack* Pack, glyph_pack* Fallback, const char* Family, uint32_t Dpi, uint32_t LcdOrder)
{
    DASSERT(LcdOrder < COUNT(FontLcdNames));
    char Name[128];
    uint32_t Lcd = LcdOrder != FONT_LCD_NONE;
    uint32_t PackDpi = FontPackDpi(Dpi, Lcd);
    snprintf(Name, sizeof(Name), "%s-%udpi/%s.glyphs", Family, PackDpi, FontPackNames[Lcd]);
    if (!FontPackOpen(Scratch, Pack, Name))
        return false;

    glyph_pack_header* Header = Pack->Header;
    if (Header->Magic != GLYPH_PACK_MAGIC || Header->Lcd != Lcd || Header->Dpi != PackDpi) {
        FontPackClose(Pack);
        return false;
    }

    glyph_pack_header Cell = FontScaledHeader(Header, Dpi);
    if (Cell.CellWidth > GLYPH_MAX_TILE_SIZE - 2 || Cell.CellHeight > GLYPH_MAX_TILE_SIZE - 2) {
        FontPackClose(Pack);
        return false;
    }

    snprintf(Name, sizeof(Name), "fallback-%upt-%udpi/%s.glyphs", Header->PointSize, PackDpi, FontPackNames[Lcd]);
    if (!FontPackOpen(Scratch, Fallback, Name))
        return true;

    glyph_pack_header* FallbackHeader = Fallback->Header;
    if (FallbackHeader->Magic != GLYPH_FALLBACK_MAGIC || FallbackHeader->Lcd != Lcd ||
        FallbackHeader->Dpi != PackDpi || FallbackHeader->PointSize != Header->PointSize)
        FontPackClose(Fallback);

    return true;
}

static uint32_t
FontFind(glyph_pack* Pack, glyph_pack* Fallback, uint32_t Codepoint, uint32_t* Style)
{
    uint32_t Index = GlyphPackFind(Pack, Codepoint, *Style);
    bool Emoji = Codepoint >= 0x2300 && CodepointWidth(Codepoint) == 2;
    if ((Index && !Emoji) || !Fallback->Data)
        return Index;

    uint32_t Found = GlyphPackFind(Fallback, Codepoint, 0);
    if (!Found || (Index && !Fallback->Glyphs[Found].Color))
        return Index;

    *Style = FONT_STYLE_FALLBACK;

    return Found;
}

static glyph_rect
FontGlyphDecode(alloc* Scratch, glyph_pack* Pack, glyph_pack* Source, glyph_pack_glyph* Glyph, uint32_t Dpi,
                uint32_t MaxWidth, uint32_t MaxHeight, uint8_t* Output)
{
    glyph_pack_header* Header = Pack->Header;
    glyph_pack_header Cell = FontScaledHeader(Header, Dpi);
    glyph_rect Rect{Glyph->Left, Glyph->Top, Glyph->Width, Glyph->Height};
    if (Source != Pack && !Glyph->Color)
        Rect.Top += Header->Baseline - Source->Header->Baseline;

    if (Dpi == Source->Header->Dpi) {
        GlyphPackDecode(Source, Glyph, Output);
    } else {
        uint8_t* Mark = Scratch->At;
        uint8_t* Decoded = PUSH_ALLOC_UNINITIALIZED(Scratch, uint8_t, GLYPH_MAX_SAMPLES);
        GlyphPackDecode(Source, Glyph, Decoded);

        uint32_t Samples = Glyph->Color ? 4 : Source->Header->Lcd ? 3 : 1;
        float Ratio = (float)Dpi / Header->Dpi;
        float Left = Rect.Left * Ratio + ((float)Cell.CellWidth - Header->CellWidth * Ratio) / 2;
        float Top = Rect.Top * Ratio + (float)Cell.Baseline - Header->Baseline * Ratio;
        Rect = GlyphScale(Decoded, Glyph->Width, Glyph->Height, Samples, Left, Top, Ratio, MaxWidth, MaxHeight, Output);
        Scratch->At = Mark;
    }

    if (Source != Pack && Glyph->Color)
        Rect.Top = ((int32_t)Cell.CellHeight - (int32_t)Rect.Height) / 2;

    return Rect;
}
