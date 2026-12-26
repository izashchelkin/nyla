#define GLYPH_PACK_MAGIC 0x324850594c47594eull
#define GLYPH_FALLBACK_MAGIC 0x324b424c4146594eull
#define GLYPH_MAX_TILE_SIZE 64
#define GLYPH_MAX_SAMPLES ((GLYPH_MAX_TILE_SIZE - 2) * (GLYPH_MAX_TILE_SIZE - 2) * 4)
#define GLYPH_CONTEXTS 64
#define GLYPH_SYMBOLS 256
#define GLYPH_TABLES 2
#define GLYPH_TABLE_BYTES (GLYPH_TABLES * GLYPH_CONTEXTS * (GLYPH_SYMBOLS + 1) * 2)
#define GLYPH_PROB_BITS 12
#define GLYPH_PROB_SCALE (1u << GLYPH_PROB_BITS)
#define GLYPH_RANS_LOW (1u << 23)

struct glyph_pack_header
{
    uint64_t Magic;
    uint64_t Size;
    uint64_t TableOffset;
    uint64_t GlyphOffset;
    uint64_t MappingOffset;
    uint32_t GlyphCount;
    uint32_t MappingCount;
    uint32_t CellWidth;
    uint32_t CellHeight;
    int32_t  Baseline;
    uint32_t Lcd;
    uint32_t Dpi;
    uint32_t PointSize;
};

struct glyph_pack_glyph
{
    uint64_t PixelOffset;
    uint32_t Width;
    uint32_t Height;
    int32_t  Left;
    int32_t  Top;
    uint32_t Color;
    uint32_t Size;
};

struct glyph_pack_mapping
{
    uint32_t Key;
    uint32_t Index;
};

struct glyph_pack
{
    uint8_t*            Data;
    glyph_pack_header*  Header;
    glyph_pack_glyph*   Glyphs;
    glyph_pack_mapping* Mappings;
    uint16_t*           Tables;
};

struct glyph_layout
{
    uint32_t Planes;
    uint32_t Width;
    uint32_t Step;
    uint32_t Pitch;
    uint32_t Height;
};

struct glyph_rect
{
    int32_t  Left;
    int32_t  Top;
    uint32_t Width;
    uint32_t Height;
};

static_assert(sizeof(glyph_pack_header) == 72);
static_assert(sizeof(glyph_pack_glyph) == 32);
static_assert(sizeof(glyph_pack_mapping) == 8);

static uint32_t
GlyphPackTileWidth(glyph_pack_header* Header, bool Color)
{
    uint32_t Width = (Color ? 2 : 3) * Header->CellWidth + 2;
    return Width < GLYPH_MAX_TILE_SIZE ? Width : GLYPH_MAX_TILE_SIZE;
}

static uint32_t
GlyphPackTileHeight(glyph_pack_header* Header)
{
    uint32_t Height = Header->CellHeight + 2;
    return Height < GLYPH_MAX_TILE_SIZE ? Height : GLYPH_MAX_TILE_SIZE;
}

static glyph_layout
GlyphPackLayout(glyph_pack_header* Header, glyph_pack_glyph* Glyph)
{
    if (Glyph->Color)
        return glyph_layout{4, Glyph->Width, 4, Glyph->Width * 4, Glyph->Height};

    if (Header->Lcd)
        return glyph_layout{1, Glyph->Width * 3, 1, Glyph->Width * 3, Glyph->Height};

    return glyph_layout{1, Glyph->Width, 1, Glyph->Width, Glyph->Height};
}

static uint32_t
GlyphBucket(uint32_t Value)
{
    uint32_t Bucket = 0;
    while (Bucket < 7 && Value > (2u << Bucket) - 2)
        ++Bucket;

    return Bucket;
}

static uint32_t
GlyphDistance(uint32_t A, uint32_t B)
{
    return A > B ? A - B : B - A;
}

static uint32_t
GlyphPredict(uint8_t* At, glyph_layout* Layout, uint32_t X, uint32_t Y, uint32_t* Context)
{
    uint32_t A = X ? At[-(int32_t)Layout->Step] : 0;
    uint32_t U = Y ? At[-(int32_t)Layout->Pitch] : 0;
    uint32_t UL = X && Y ? At[-(int32_t)(Layout->Pitch + Layout->Step)] : 0;
    uint32_t UR = Y && X + 1 < Layout->Width ? At[(int32_t)Layout->Step - (int32_t)Layout->Pitch] : 0;
    *Context = GlyphBucket(GlyphDistance(A, UL)) * 8 + GlyphBucket(GlyphDistance(U, UL) + GlyphDistance(UR, U));
    uint32_t Low = A < U ? A : U;
    uint32_t High = A < U ? U : A;
    if (UL >= High)
        return Low;

    if (UL <= Low)
        return High;

    return A + U - UL;
}

static void
GlyphPackDecode(glyph_pack* Pack, glyph_pack_glyph* Glyph, uint8_t* Output)
{
    glyph_layout Layout = GlyphPackLayout(Pack->Header, Glyph);
    uint16_t* Tables = Pack->Tables + (Glyph->Color ? GLYPH_CONTEXTS * (GLYPH_SYMBOLS + 1) : 0);
    uint8_t* In = Pack->Data + Glyph->PixelOffset;
    uint8_t* End = In + Glyph->Size;
    uint32_t State = 0;
    for (uint32_t Byte = 0; Byte < 4 && In < End; ++Byte)
        State |= (uint32_t)*In++ << (Byte * 8);

    for (uint32_t Plane = 0; Plane < Layout.Planes; ++Plane) {
        for (uint32_t Y = 0; Y < Layout.Height; ++Y) {
            for (uint32_t X = 0; X < Layout.Width; ++X) {
                uint8_t* At = Output + Plane + Y * Layout.Pitch + X * Layout.Step;
                uint32_t Context = 0;
                uint32_t Prediction = GlyphPredict(At, &Layout, X, Y, &Context);
                uint16_t* Cum = Tables + Context * (GLYPH_SYMBOLS + 1);
                uint32_t Slot = State & (GLYPH_PROB_SCALE - 1);
                uint32_t Begin = 0;
                uint32_t Limit = GLYPH_SYMBOLS;

                while (Limit - Begin > 1) {
                    uint32_t Middle = (Begin + Limit) / 2;
                    if (Cum[Middle] <= Slot)
                        Begin = Middle;
                    else
                        Limit = Middle;
                }

                State = (uint32_t)(Cum[Begin + 1] - Cum[Begin]) * (State >> GLYPH_PROB_BITS) + Slot - Cum[Begin];
                while (State < GLYPH_RANS_LOW && In < End)
                    State = (State << 8) | *In++;

                *At = (uint8_t)(Prediction + Begin);
            }
        }
    }
}

static glyph_rect
GlyphScale(uint8_t* Source, uint32_t Width, uint32_t Height, uint32_t Samples, float Left, float Top, float Ratio,
           uint32_t MaxWidth, uint32_t MaxHeight, uint8_t* Output)
{
    glyph_rect Rect{(int32_t)Floor32(Left), (int32_t)Floor32(Top), 0, 0};
    if (!Width || !Height)
        return Rect;

    uint32_t ScaledWidth = (uint32_t)((int32_t)Ceil32(Left + Width * Ratio) - Rect.Left);
    uint32_t ScaledHeight = (uint32_t)((int32_t)Ceil32(Top + Height * Ratio) - Rect.Top);
    Rect.Width = ScaledWidth < MaxWidth ? ScaledWidth : MaxWidth;
    Rect.Height = ScaledHeight < MaxHeight ? ScaledHeight : MaxHeight;
    float Step = 1 / Ratio;
    float Area = Ratio * Ratio;

    for (uint32_t Y = 0; Y < Rect.Height; ++Y) {
        float V0 = (Rect.Top + (int32_t)Y - Top) * Step;
        float V1 = V0 + Step;
        int32_t RowBegin = (int32_t)MaxF32(0.0f, Floor32(V0));
        int32_t RowEnd = (int32_t)MinF32((float)Height, Ceil32(V1));

        for (uint32_t X = 0; X < Rect.Width; ++X) {
            float U0 = (Rect.Left + (int32_t)X - Left) * Step;
            float U1 = U0 + Step;
            int32_t ColumnBegin = (int32_t)MaxF32(0.0f, Floor32(U0));
            int32_t ColumnEnd = (int32_t)MinF32((float)Width, Ceil32(U1));
            float Sum[4]{};

            for (int32_t Row = RowBegin; Row < RowEnd; ++Row) {
                float RowWeight = MinF32(V1, (float)(Row + 1)) - MaxF32(V0, (float)Row);
                for (int32_t Column = ColumnBegin; Column < ColumnEnd; ++Column) {
                    float Weight = RowWeight * (MinF32(U1, (float)(Column + 1)) - MaxF32(U0, (float)Column));
                    uint8_t* At = Source + ((uint32_t)Row * Width + (uint32_t)Column) * Samples;
                    if (Samples != 4) {
                        for (uint32_t Sample = 0; Sample < Samples; ++Sample)
                            Sum[Sample] += At[Sample] * Weight;
                        continue;
                    }

                    float Alpha = At[3] * Weight;
                    for (uint32_t Sample = 0; Sample < 3; ++Sample)
                        Sum[Sample] += At[Sample] * Alpha;
                    Sum[3] += Alpha;
                }
            }

            uint8_t* To = Output + (Y * Rect.Width + X) * Samples;
            if (Samples != 4) {
                for (uint32_t Sample = 0; Sample < Samples; ++Sample)
                    To[Sample] = (uint8_t)MinF32(255.0f, Round32(Sum[Sample] * Area));
                continue;
            }

            for (uint32_t Sample = 0; Sample < 3; ++Sample)
                To[Sample] = Sum[3] > 0 ? (uint8_t)MinF32(255.0f, Round32(Sum[Sample] / Sum[3])) : 0;
            To[3] = (uint8_t)MinF32(255.0f, Round32(Sum[3] * Area));
        }
    }

    return Rect;
}

static uint32_t
GlyphPackFind(glyph_pack* Pack, uint32_t Codepoint, uint32_t Style)
{
    if (Codepoint > 0x10ffff || Style > 3)
        return 0;

    uint32_t Key = Codepoint * 4 + Style;
    uint32_t Begin = 0;
    uint32_t End = Pack->Header->MappingCount;

    while (Begin < End) {
        uint32_t Middle = Begin + (End - Begin) / 2;
        glyph_pack_mapping* Mapping = Pack->Mappings + Middle;
        if (Mapping->Key == Key)
            return Mapping->Index;

        if (Mapping->Key < Key)
            Begin = Middle + 1;
        else
            End = Middle;
    }

    return 0;
}

static bool
GlyphPackRead(glyph_pack* Pack, uint8_t* Data, uint64_t Size)
{
    if (Size < sizeof(glyph_pack_header) || (uintptr_t)Data % alignof(glyph_pack_header))
        return false;

    glyph_pack_header* Header = (glyph_pack_header*)Data;
    if ((Header->Magic != GLYPH_PACK_MAGIC && Header->Magic != GLYPH_FALLBACK_MAGIC) || Header->Size != Size || Header->Lcd > 1 ||
        !Header->CellWidth || Header->CellWidth > GLYPH_MAX_TILE_SIZE - 2 ||
        !Header->CellHeight || Header->CellHeight > GLYPH_MAX_TILE_SIZE - 2 || Header->Baseline < 0 || Header->Baseline > 4096 ||
        !Header->Dpi || !Header->PointSize)
        return false;

    if (Header->TableOffset < sizeof(glyph_pack_header) || Header->TableOffset % 2 ||
        Header->TableOffset > Size || Size - Header->TableOffset < GLYPH_TABLE_BYTES)
        return false;

    uint64_t PixelBegin = Header->TableOffset + GLYPH_TABLE_BYTES;
    if (!Header->GlyphCount || Header->GlyphCount > 0x440000 ||
        Header->MappingCount > 0x440000 || Header->GlyphOffset < PixelBegin ||
        Header->GlyphOffset > Size || Header->GlyphOffset % alignof(glyph_pack_glyph) ||
        Header->GlyphCount > (Size - Header->GlyphOffset) / sizeof(glyph_pack_glyph))
        return false;

    uint64_t GlyphEnd = Header->GlyphOffset + (uint64_t)Header->GlyphCount * sizeof(glyph_pack_glyph);
    if (Header->MappingOffset < GlyphEnd || Header->MappingOffset > Size ||
        Header->MappingOffset % alignof(glyph_pack_mapping) ||
        Header->MappingCount > (Size - Header->MappingOffset) / sizeof(glyph_pack_mapping))
        return false;

    glyph_pack Result{Data, Header, (glyph_pack_glyph*)(Data + Header->GlyphOffset),
                      (glyph_pack_mapping*)(Data + Header->MappingOffset), (uint16_t*)(Data + Header->TableOffset)};

    for (uint32_t Table = 0; Table < GLYPH_TABLES * GLYPH_CONTEXTS; ++Table) {
        uint16_t* Cum = Result.Tables + Table * (GLYPH_SYMBOLS + 1);
        if (Cum[0] || (Cum[GLYPH_SYMBOLS] && Cum[GLYPH_SYMBOLS] != GLYPH_PROB_SCALE))
            return false;

        for (uint32_t Symbol = 0; Symbol < GLYPH_SYMBOLS; ++Symbol) {
            if (Cum[Symbol] > Cum[Symbol + 1])
                return false;
        }
    }

    uint32_t TileHeight = GlyphPackTileHeight(Header);
    for (uint32_t Index = 0; Index < Header->GlyphCount; ++Index) {
        glyph_pack_glyph* Glyph = Result.Glyphs + Index;
        if (Glyph->Color > 1 || Glyph->Width > GlyphPackTileWidth(Header, Glyph->Color) - 2 ||
            Glyph->Height > TileHeight - 2 || Glyph->Left < -4096 || Glyph->Left > 4096 ||
            Glyph->Top < -4096 || Glyph->Top > 4096)
            return false;

        if (Glyph->PixelOffset < PixelBegin || Glyph->PixelOffset > Header->GlyphOffset ||
            Glyph->Size > Header->GlyphOffset - Glyph->PixelOffset)
            return false;
    }

    for (uint32_t Index = 0; Index < Header->MappingCount; ++Index) {
        glyph_pack_mapping* Mapping = Result.Mappings + Index;
        uint32_t Codepoint = Mapping->Key / 4;
        if (Codepoint > 0x10ffff || (Codepoint >= 0xd800 && Codepoint <= 0xdfff) ||
            !Mapping->Index || Mapping->Index >= Header->GlyphCount ||
            (Index && Mapping[-1].Key >= Mapping->Key))
            return false;
    }

    for (uint32_t Style = 0; Style < 4 && Header->Magic == GLYPH_PACK_MAGIC; ++Style) {
        if (!GlyphPackFind(&Result, '?', Style))
            return false;
    }

    *Pack = Result;

    return true;
}
