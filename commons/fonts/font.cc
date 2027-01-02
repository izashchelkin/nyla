#define FONT_UPLOAD_TILES 256
#define FONT_UPLOAD_COLOR_TILES 16

struct font_glyph
{
    uint32_t Index;
    uint64_t Frame;
    uint32_t Style;
    uint16_t ColorSlot;
    float4   UV;
    float4   Rect;
};

struct font_mapping
{
    uint32_t Key;
    uint32_t Index;
    uint32_t Style;
    uint32_t Slot;
};

struct font_dirty_range
{
    uint32_t Begin;
    uint32_t End;
};

struct text_font
{
    uint32_t                 CellWidth;
    uint32_t                 CellHeight;
    uint32_t                 TileWidth;
    uint32_t                 TileHeight;
    uint32_t                 Columns;
    uint32_t                 ColorTileWidth;
    uint32_t                 LcdOrder;
    uint32_t                 Dpi;
    int32_t                  Baseline;
    glyph_pack               Pack;
    glyph_pack               FallbackPack;
    uint16_t                 ColorOwners[256];
    rhi_texture              ColorTexture;
    rhi_sampled_texture_view ColorView;
    rhi_texture_copy_region  ColorRegions[FONT_UPLOAD_COLOR_TILES];
    uint32_t                 ColorRegionCount;
    rhi_texture              GlyphTexture;
    rhi_sampled_texture_view GlyphView;
    rhi_texture_upload       GlyphUpload;
    uint8_t*                 GlyphPixels;
    bool                     GlyphDirty;
    bool                     GlyphFullUpload;
    font_dirty_range         GlyphRanges[4];
    uint32_t                 UploadBytes;
    font_glyph               Glyphs[4096];
    uint32_t                 Count;
    uint32_t                 Reclaim;
    uint64_t                 Frame;
    uint64_t                 LoadDeadline;
    uint16_t                 Fallback[4];
    uint16_t                 Slots[8192];
    font_mapping             Ascii[4][95];
    font_mapping             Mappings[2048];
    bool                     Loaded;
    bool                     LoadDeferred;
    rhi_texture              Texture;
    rhi_sampled_texture_view View;
    rhi_sampler              Sampler;
    rhi_texture_copy_region  Regions[FONT_UPLOAD_TILES];
    uint32_t                 RegionCount;
    rhi_buffer               Staging;
    uint8_t*                 StagingData;
    uint32_t                 StagingUsed;
    uint32_t                 StagingSize;
};

static rhi_texture_format
FontFormat(text_font* Font, bool Color)
{
    if (Color)
        return R8G8B8A8_sRGB;

    return Font->LcdOrder ? R8G8B8A8_UNORM : R8_UNORM;
}

static uint32_t
FontTileBytes(text_font* Font, bool Color)
{
    uint32_t Alignment = MAX(4u, (uint32_t)RhiGetOptimalBufferCopyOffsetAlignment());
    uint32_t Pitch = RhiGetTextureCopyRowPitch(FontFormat(Font, Color), Color ? Font->ColorTileWidth : Font->TileWidth);
    return ALIGN_UP(Pitch * Font->TileHeight, Alignment);
}

static void
FontColorInit(text_font* Font)
{
    Font->ColorTexture =
        RhiCreateTexture("FontEmoji", Font->ColorTileWidth * 16, Font->TileHeight * 16, 1, MemoryUsage_GpuOnly,
                         (rhi_texture_usage)(TextureUsage_TransferDst | TextureUsage_ShaderSampled), R8G8B8A8_sRGB);
    Font->ColorView = RhiCreateSampledTextureView("FontEmoji", Font->ColorTexture, TextureFormatNone);
}

static void
FontMetrics(text_font* Font, uint32_t LcdOrder, uint32_t Dpi)
{
    glyph_pack_header Header = FontScaledHeader(Font->Pack.Header, Dpi);
    DASSERT(Header.CellWidth <= GLYPH_MAX_TILE_SIZE - 2 && Header.CellHeight <= GLYPH_MAX_TILE_SIZE - 2);
    Font->LcdOrder = LcdOrder;
    Font->Dpi = Dpi;
    Font->CellWidth = Header.CellWidth;
    Font->CellHeight = Header.CellHeight;
    Font->Baseline = Header.Baseline;
    Font->TileWidth = GlyphPackTileWidth(&Header, false);
    Font->TileHeight = GlyphPackTileHeight(&Header);
    Font->ColorTileWidth = GlyphPackTileWidth(&Header, true);
    if (!Font->FallbackPack.Header)
        return;

    glyph_pack_header Fallback = FontScaledHeader(Font->FallbackPack.Header, Dpi);
    Font->TileWidth = MAX(Font->TileWidth, GlyphPackTileWidth(&Fallback, false));
    Font->TileHeight = MAX(Font->TileHeight, GlyphPackTileHeight(&Fallback));
    Font->ColorTileWidth = MAX(Font->ColorTileWidth, GlyphPackTileWidth(&Fallback, true));
}

static bool
FontOpen(text_font* Font, alloc* Scratch, const char* Family, uint32_t Dpi, uint32_t LcdOrder)
{
    if (!FontPacksOpen(Scratch, &Font->Pack, &Font->FallbackPack, Family, Dpi, LcdOrder))
        return false;

    FontMetrics(Font, LcdOrder, Dpi);

    return true;
}

static void
FontRelease(text_font* Font)
{
    FontPackClose(&Font->Pack);
    FontPackClose(&Font->FallbackPack);

    if (Font->ColorTexture) {
        RhiDestroySampledTextureView(Font->ColorView);
        RhiDestroyTexture(Font->ColorTexture);
    }

    if (Font->Texture) {
        RhiDestroySampledTextureView(Font->View);
        RhiDestroyTexture(Font->Texture);
        RhiDestroySampler(Font->Sampler);
        RhiDestroyBuffer(Font->Staging);
        RhiDestroySampledTextureView(Font->GlyphView);
        RhiDestroyTexture(Font->GlyphTexture);
        RhiDestroyTextureUpload(&Font->GlyphUpload);
    }

    *Font = text_font{};
}

static uint32_t
FontHash(uint32_t Index, uint32_t Style)
{
    return (Index * 2654435761u + Style * 97u) % 8192;
}

static void
FontRemove(text_font* Font, uint32_t Slot)
{
    font_glyph* Glyph = Font->Glyphs + Slot;
    if (Glyph->ColorSlot)
        Font->ColorOwners[Glyph->ColorSlot - 1] = 0;

    uint32_t Hash = FontHash(Glyph->Index, Glyph->Style);

    while (Font->Slots[Hash] != Slot)
        Hash = (Hash + 1) % COUNT(Font->Slots);
    Font->Slots[Hash] = 0;

    for (uint32_t At = (Hash + 1) % COUNT(Font->Slots); Font->Slots[At]; At = (At + 1) % COUNT(Font->Slots)) {
        uint16_t Moved = Font->Slots[At];
        Font->Slots[At] = 0;
        font_glyph* Entry = Font->Glyphs + Moved;
        uint32_t Dest = FontHash(Entry->Index, Entry->Style);

        while (Font->Slots[Dest])
            Dest = (Dest + 1) % COUNT(Font->Slots);
        Font->Slots[Dest] = Moved;
    }
}

static void
FontDirtyRange(font_dirty_range* Range, uint32_t Begin, uint32_t End)
{
    Range->Begin = Range->End ? MIN(Range->Begin, Begin) : Begin;
    Range->End = MAX(Range->End, End);
}

static font_glyph*
FontGlyphIndex(text_font* Font, alloc* Scratch, uint32_t Index, uint32_t Style)
{
    uint32_t Hash = FontHash(Index, Style);
    while (Font->Slots[Hash]) {
        font_glyph* Cached = Font->Glyphs + Font->Slots[Hash];
        if (Cached->Index == Index && Cached->Style == Style) {
            Cached->Frame = Font->Frame;
            return Cached;
        }

        Hash = (Hash + 1) % COUNT(Font->Slots);
    }

    if (Font->Loaded && Font->LoadDeadline && GetMonoTimeMicros() >= Font->LoadDeadline) {
        Font->LoadDeferred = true;
        return Font->Glyphs + Font->Fallback[Style % 4];
    }

    uint32_t Tiles = Font->Columns * Font->Columns;
    uint32_t Slot = Font->Count;
    if (Slot == Tiles) {
        for (uint32_t Attempt = 5; Attempt < Tiles; ++Attempt) {
            uint32_t Candidate = Font->Reclaim++;
            if (Font->Reclaim == Tiles)
                Font->Reclaim = 5;

            if (Font->Glyphs[Candidate].Frame != Font->Frame) {
                Slot = Candidate;
                break;
            }
        }

        if (Slot == Tiles)
            return Font->Glyphs + Font->Fallback[Style % 4];
    }

    glyph_pack* Pack = Style == FONT_STYLE_FALLBACK ? &Font->FallbackPack : &Font->Pack;
    glyph_pack_glyph* Bitmap = Pack->Glyphs + Index;
    bool Color = Bitmap->Color != 0;
    uint32_t TileBytes = FontTileBytes(Font, Color);
    if (Font->StagingUsed + TileBytes > Font->StagingSize ||
        (Color ? Font->ColorRegionCount == COUNT(Font->ColorRegions) : Font->RegionCount == COUNT(Font->Regions))) {
        Font->LoadDeferred = true;
        return Font->Glyphs + Font->Fallback[Style % 4];
    }

    Font->Loaded = true;
    uint32_t ColorSlot = 0;
    if (Color) {
        for (; ColorSlot < COUNT(Font->ColorOwners); ++ColorSlot) {
            uint32_t Owner = Font->ColorOwners[ColorSlot];
            if (!Owner || Owner == Slot || Font->Glyphs[Owner].Frame != Font->Frame)
                break;
        }

        if (ColorSlot == COUNT(Font->ColorOwners))
            return Font->Glyphs + Font->Fallback[Style % 4];

        uint32_t Owner = Font->ColorOwners[ColorSlot];
        if (Owner && Owner != Slot) {
            Slot = Owner;
            Hash = FontHash(Index, Style);
            while (Font->Slots[Hash])
                Hash = (Hash + 1) % COUNT(Font->Slots);
        }
    }

    if (Color && !Font->ColorTexture)
        FontColorInit(Font);

    if (Slot < Font->Count) {
        FontRemove(Font, Slot);
        Hash = FontHash(Index, Style);
        while (Font->Slots[Hash])
            Hash = (Hash + 1) % COUNT(Font->Slots);
    } else {
        ++Font->Count;
    }

    Font->Slots[Hash] = (uint16_t)Slot;
    font_glyph* Glyph = Font->Glyphs + Slot;
    Glyph->Index = Index;
    Glyph->Frame = Font->Frame;
    Glyph->Style = Style;
    Glyph->ColorSlot = Color ? (uint16_t)(ColorSlot + 1) : 0;
    uint32_t TileWidth = Color ? Font->ColorTileWidth : Font->TileWidth;
    uint32_t TileHeight = Font->TileHeight;
    uint32_t Columns = Color ? 16 : Font->Columns;
    uint32_t AtlasWidth = TileWidth * Columns;
    uint32_t AtlasHeight = TileHeight * Columns;
    uint32_t Tile = Color ? ColorSlot : Slot;
    uint32_t X = (Tile % Columns) * TileWidth;
    uint32_t Y = (Tile / Columns) * TileHeight;
    uint32_t Channels = Color || Font->LcdOrder ? 4 : 1;
    uint32_t Pitch = RhiGetTextureCopyRowPitch(FontFormat(Font, Color), TileWidth);
    uint32_t Offset = Font->StagingUsed;
    uint8_t* Pixels = Font->StagingData + Offset;
    Font->StagingUsed += TileBytes;
    memset(Pixels, 0, Pitch * TileHeight);

    uint8_t* Mark = Scratch->At;
    uint8_t* Decoded = PUSH_ALLOC_UNINITIALIZED(Scratch, uint8_t, GLYPH_MAX_SAMPLES);
    glyph_rect Rect = FontGlyphDecode(Scratch, &Font->Pack, Pack, Bitmap, Font->Dpi, TileWidth - 2, TileHeight - 2, Decoded);
    uint32_t Samples = Color ? 4 : Font->LcdOrder ? 3 : 1;
    uint32_t Red = Font->LcdOrder == FONT_LCD_BGR && !Color ? 2 : 0;
    uint32_t W = Rect.Width;
    uint32_t H = Rect.Height;

    for (uint32_t Row = 0; Row < H; ++Row) {
        uint8_t* Source = Decoded + Row * W * Samples;
        uint8_t* Dest = Pixels + (Row + 1) * Pitch + Channels;
        if (Samples == Channels) {
            memcpy(Dest, Source, W * Channels);
            continue;
        }

        for (uint32_t Column = 0; Column < W; ++Column) {
            uint8_t* From = Source + Column * 3;
            uint8_t* To = Dest + Column * 4;
            To[0] = From[Red];
            To[1] = From[1];
            To[2] = From[2 - Red];
            To[3] = MAX(From[0], MAX(From[1], From[2]));
        }
    }

    Scratch->At = Mark;
    RhiBufferMarkWritten(Font->Staging, Offset, Pitch * TileHeight);
    rhi_texture_copy_region Region{0, X, Y, TileWidth, TileHeight, Offset, Pitch};
    if (Color)
        Font->ColorRegions[Font->ColorRegionCount++] = Region;
    else
        Font->Regions[Font->RegionCount++] = Region;

    Glyph->UV = float4{(float)(X + 1) / AtlasWidth, (float)(Y + 1) / AtlasHeight, (float)(X + 1 + W) / AtlasWidth,
                       (float)(Y + 1 + H) / AtlasHeight};
    Glyph->Rect = float4{(float)Rect.Left, (float)Rect.Top, (float)W, (float)H};

    if (Color)
        Font->ColorOwners[ColorSlot] = (uint16_t)Slot;

    uint8_t* Metadata =
        Font->GlyphPixels + (Slot / 1024) * 2 * Font->GlyphUpload.RowPitches[0] + (Slot % 1024) * sizeof(float4);
    memcpy(Metadata, &Glyph->Rect, sizeof(float4));
    memcpy(Metadata + Font->GlyphUpload.RowPitches[0], &Glyph->UV, sizeof(float4));
    FontDirtyRange(Font->GlyphRanges + Slot / 1024, Slot % 1024, Slot % 1024 + 1);
    Font->GlyphDirty = true;

    return Glyph;
}

static font_glyph*
FontGlyph(text_font* Font, alloc* Scratch, uint32_t Codepoint, uint32_t Style)
{
    DASSERT(Style < 4);
    uint32_t Key = Codepoint * 4 + Style + 1;
    font_mapping* Mapping =
        Codepoint >= 32 && Codepoint < 127
            ? Font->Ascii[Style] + (Codepoint - 32)
            : Font->Mappings + ((Codepoint * 2654435761u + Style) % COUNT(Font->Mappings));
    if (Mapping->Key != Key) {
        uint32_t Found = Style;
        uint32_t Index = FontFind(&Font->Pack, &Font->FallbackPack, Codepoint, &Found);
        *Mapping = font_mapping{Key, Index, Found, 0};
    }

    if (!Mapping->Index)
        return Font->Glyphs + Font->Fallback[Style];

    font_glyph* Glyph = Font->Glyphs + Mapping->Slot;
    if (!Mapping->Slot || Glyph->Index != Mapping->Index || Glyph->Style != Mapping->Style) {
        Glyph = FontGlyphIndex(Font, Scratch, Mapping->Index, Mapping->Style);
        Mapping->Slot = (uint32_t)(Glyph - Font->Glyphs);
    }

    Glyph->Frame = Font->Frame;
    return Glyph;
}

static void
FontInit(text_font* Font, alloc* Scratch, uint32_t Columns)
{
    DASSERT(Font->Pack.Data && !Font->Texture && Columns * Columns <= COUNT(Font->Glyphs));
    Font->Columns = Columns;
    Font->GlyphTexture =
        RhiCreateTexture("FontGlyphs", 1024, 8, 1, MemoryUsage_GpuOnly,
                         (rhi_texture_usage)(TextureUsage_TransferDst | TextureUsage_ShaderSampled), R32G32B32A32_Float);
    Font->GlyphView = RhiCreateSampledTextureView("FontGlyphs", Font->GlyphTexture, TextureFormatNone);
    Font->GlyphUpload.Format = R32G32B32A32_Float;
    Font->GlyphUpload.Width = 1024;
    Font->GlyphUpload.Height = 8;
    Font->GlyphUpload.MipCount = 1;
    Font->GlyphUpload.RowPitches[0] = RhiGetTextureCopyRowPitch(R32G32B32A32_Float, 1024);
    Font->GlyphUpload.Staging = RhiCreateBuffer("FontGlyphUpload", Font->GlyphUpload.RowPitches[0] * 8,
                                                BufferUsage_CopySrc, MemoryUsage_CpuToGpu);
    Font->GlyphFullUpload = true;
    Font->GlyphPixels = RhiMapBuffer(Font->GlyphUpload.Staging);
    memset(Font->GlyphPixels, 0, Font->GlyphUpload.RowPitches[0] * 8);
    Font->Count = 1;
    Font->Reclaim = 5;
    Font->Frame = 1;
    Font->Texture =
        RhiCreateTexture("FontFont", Font->TileWidth * Columns, Font->TileHeight * Columns, 1, MemoryUsage_GpuOnly,
                         (rhi_texture_usage)(TextureUsage_TransferDst | TextureUsage_ShaderSampled), FontFormat(Font, false));
    Font->View = RhiCreateSampledTextureView("FontFont", Font->Texture, TextureFormatNone);
    Font->Sampler = RhiCreateSampler("FontFont", FilterNearest, FilterNearest, AddressClampToEdge,
                                     AddressClampToEdge, AddressClampToEdge, 1);
    Font->StagingSize = FONT_UPLOAD_TILES * FontTileBytes(Font, false) + FONT_UPLOAD_COLOR_TILES * FontTileBytes(Font, true);
    Font->Staging = RhiCreateBuffer("FontUpload", Font->StagingSize, BufferUsage_CopySrc, MemoryUsage_CpuToGpu);
    Font->StagingData = RhiMapBuffer(Font->Staging);
    Font->ColorView = Font->View;

    for (uint32_t Style = 0; Style < 4; ++Style) {
        Font->Fallback[Style % 4] = (uint16_t)(FontGlyph(Font, Scratch, '?', Style) - Font->Glyphs);
        DASSERT(Font->Fallback[Style % 4] == Style + 1);
    }
}

static uint32_t
FontUploadRanges(rhi_cmdlist Cmd, rhi_texture Texture, rhi_texture_upload* Upload, font_dirty_range* Ranges,
                 uint32_t Count, uint32_t RowHeight, uint32_t Channels, bool Full)
{
    uint32_t Pitch = Upload->RowPitches[0];
    uint32_t Alignment = MAX(Channels, RhiGetOptimalBufferCopyOffsetAlignment());
    uint32_t Bytes = 0;

    if (Full || Pitch % Alignment) {
        Bytes = Pitch * Upload->Height;
        RhiBufferMarkWritten(Upload->Staging, 0, Bytes);
        RhiCmdUploadTexture(Cmd, Texture, Upload, TextureState_ShaderRead);
    } else {
        rhi_texture_copy_region Regions[64]{};
        uint32_t RegionCount = 0;
        DASSERT(Count <= COUNT(Regions));

        for (uint32_t Row = 0; Row < Count; ++Row) {
            font_dirty_range* Range = Ranges + Row;
            if (!Range->End)
                continue;

            uint32_t X = (Range->Begin * Channels / Alignment * Alignment) / Channels;
            uint32_t Width = Range->End - X;
            uint32_t Offset = Row * RowHeight * Pitch + X * Channels;
            RhiBufferMarkWritten(Upload->Staging, Offset, (RowHeight - 1) * Pitch + Width * Channels);
            Regions[RegionCount++] = rhi_texture_copy_region{0, X, Row * RowHeight, Width, RowHeight, Offset, Pitch};
            Bytes += Width * RowHeight * Channels;
        }

        RhiCmdUploadTextureRegions(Cmd, Texture, Upload->Staging, Regions, RegionCount, TextureState_ShaderRead);
    }

    memset(Ranges, 0, Count * sizeof(font_dirty_range));
    return Bytes;
}

static void
FontUpload(text_font* Font, rhi_cmdlist Cmd)
{
    Font->UploadBytes = 0;
    if (Font->GlyphDirty) {
        Font->UploadBytes += FontUploadRanges(Cmd, Font->GlyphTexture, &Font->GlyphUpload, Font->GlyphRanges,
                                              COUNT(Font->GlyphRanges), 2, 16, Font->GlyphFullUpload);
        Font->GlyphDirty = Font->GlyphFullUpload = false;
    }

    for (uint32_t Region = 0; Region < Font->RegionCount; ++Region)
        Font->UploadBytes += Font->Regions[Region].Width * Font->Regions[Region].Height * (Font->LcdOrder ? 4 : 1);

    for (uint32_t Region = 0; Region < Font->ColorRegionCount; ++Region)
        Font->UploadBytes += Font->ColorRegions[Region].Width * Font->ColorRegions[Region].Height * 4;

    RhiCmdUploadTextureRegions(Cmd, Font->Texture, Font->Staging, Font->Regions, Font->RegionCount, TextureState_ShaderRead);
    RhiCmdUploadTextureRegions(Cmd, Font->ColorTexture, Font->Staging, Font->ColorRegions, Font->ColorRegionCount,
                               TextureState_ShaderRead);
    Font->RegionCount = Font->ColorRegionCount = Font->StagingUsed = 0;
}
