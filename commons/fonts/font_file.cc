#define FONT_DIRECTORY "nyla/fonts/2/"

static bool
GlyphPackAccept(void* Context, uint8_t* Data, uint64_t Size)
{
    return GlyphPackRead((glyph_pack*)Context, Data, Size);
}

static bool
GlyphPackMap(alloc* Scratch, glyph_pack* Pack, const char* Path)
{
    return ShareFileTry(Scratch, Path, 0, GlyphPackAccept, Pack);
}

static void
FontPackClose(glyph_pack* Pack)
{
    if (!Pack->Data)
        return;

    FileUnmap(Pack->Data, Pack->Header->Size);
    *Pack = glyph_pack{};
}

static bool
FontPackOpen(alloc* Scratch, glyph_pack* Pack, const char* Name)
{
    return ShareFileOpen(Scratch, FONT_DIRECTORY, Name, GlyphPackAccept, Pack);
}
