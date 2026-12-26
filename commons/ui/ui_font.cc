#define UI_FONT_FIRST 0x20
#define UI_FONT_GLYPH_COUNT 96
#define UI_FONT_GLYPH_W 8
#define UI_FONT_GLYPH_H 16

#define UI_FONT_SDF_SCALE 4
#define UI_FONT_SDF_PAD 6
#define UI_FONT_SDF_RANGE 6.0f
#define UI_FONT_CELL_W (UI_FONT_GLYPH_W * UI_FONT_SDF_SCALE + UI_FONT_SDF_PAD * 2)
#define UI_FONT_CELL_H (UI_FONT_GLYPH_H * UI_FONT_SDF_SCALE + UI_FONT_SDF_PAD * 2)
#define UI_FONT_ATLAS_W ((UI_FONT_GLYPH_COUNT + 1) * UI_FONT_CELL_W)
#define UI_FONT_ATLAS_H UI_FONT_CELL_H

enum ui_font_mode
{
    UiFont_Sdf,
    UiFont_Coverage,
    UiFont_Lcd,
    UiFont_Color,
};

struct ui_font_glyph
{
    float2 UV0;
    float2 UV1;
    float2 Offset;
    float2 Size;
    float  Advance;
};

struct ui_loaded_glyph
{
    ui_font_glyph Glyph;
    ui_font_mode  Mode;
    uint32_t      TextureIndex;
};

typedef ui_loaded_glyph (*ui_font_load)(void* Context, uint32_t Codepoint);

struct ui_font
{
    ui_font_glyph* Glyphs;
    uint32_t       FirstGlyph;
    uint32_t       GlyphCount;
    uint32_t       FallbackGlyph;
    float          LineHeight;
    ui_font_mode   Mode;
    float          CellAdvance;
    ui_font_load   Load;
    void*          LoadContext;
};

static ui_font
UiBuildDefaultFont(ui_font_glyph* Glyphs)
{
    for (uint32_t i = 0; i < UI_FONT_GLYPH_COUNT; ++i) {
        Glyphs[i] =
            ui_font_glyph{float2{(float)(i * UI_FONT_CELL_W + UI_FONT_SDF_PAD) / UI_FONT_ATLAS_W,
                                 (float)UI_FONT_SDF_PAD / UI_FONT_ATLAS_H},
                          float2{(float)(i * UI_FONT_CELL_W + UI_FONT_SDF_PAD + UI_FONT_GLYPH_W * UI_FONT_SDF_SCALE) /
                                     UI_FONT_ATLAS_W,
                                 (float)(UI_FONT_SDF_PAD + UI_FONT_GLYPH_H * UI_FONT_SDF_SCALE) / UI_FONT_ATLAS_H},
                          float2{}, float2{UI_FONT_GLYPH_W, UI_FONT_GLYPH_H}, UI_FONT_GLYPH_W};
    }

    return ui_font{Glyphs, UI_FONT_FIRST, UI_FONT_GLYPH_COUNT, '?' - UI_FONT_FIRST, UI_FONT_GLYPH_H, UiFont_Sdf, 0, nullptr, nullptr};
}

static uint32_t UiFontGlyphs[UI_FONT_GLYPH_COUNT][4] = {
    { 0x00000000, 0x00000000, 0x00000000, 0x00000000 },
    { 0x00001010, 0x10101010, 0x10001010, 0x00000000 },
    { 0x00242424, 0x00000000, 0x00000000, 0x00000000 },
    { 0x00002424, 0x247E2424, 0x7E242424, 0x00000000 },
    { 0x0010107C, 0x9290907C, 0x1212927C, 0x10100000 },
    { 0x00006494, 0x68081010, 0x202C524C, 0x00000000 },
    { 0x00001824, 0x2418304A, 0x4444443A, 0x00000000 },
    { 0x00101010, 0x00000000, 0x00000000, 0x00000000 },
    { 0x00000810, 0x20202020, 0x20201008, 0x00000000 },
    { 0x00002010, 0x08080808, 0x08081020, 0x00000000 },
    { 0x00000000, 0x0024187E, 0x18240000, 0x00000000 },
    { 0x00000000, 0x0010107C, 0x10100000, 0x00000000 },
    { 0x00000000, 0x00000000, 0x00001010, 0x20000000 },
    { 0x00000000, 0x0000007E, 0x00000000, 0x00000000 },
    { 0x00000000, 0x00000000, 0x00001010, 0x00000000 },
    { 0x00000404, 0x08081010, 0x20204040, 0x00000000 },
    { 0x00003C42, 0x42464A52, 0x6242423C, 0x00000000 },
    { 0x00000818, 0x28080808, 0x0808083E, 0x00000000 },
    { 0x00003C42, 0x42020408, 0x1020407E, 0x00000000 },
    { 0x00003C42, 0x42021C02, 0x0242423C, 0x00000000 },
    { 0x00000206, 0x0A122242, 0x7E020202, 0x00000000 },
    { 0x00007E40, 0x40407C02, 0x0202423C, 0x00000000 },
    { 0x00001C20, 0x40407C42, 0x4242423C, 0x00000000 },
    { 0x00007E02, 0x02040408, 0x08101010, 0x00000000 },
    { 0x00003C42, 0x42423C42, 0x4242423C, 0x00000000 },
    { 0x00003C42, 0x4242423E, 0x02020438, 0x00000000 },
    { 0x00000000, 0x00101000, 0x00001010, 0x00000000 },
    { 0x00000000, 0x00101000, 0x00001010, 0x20000000 },
    { 0x00000004, 0x08102040, 0x20100804, 0x00000000 },
    { 0x00000000, 0x007E0000, 0x7E000000, 0x00000000 },
    { 0x00000040, 0x20100804, 0x08102040, 0x00000000 },
    { 0x00003C42, 0x42420408, 0x08000808, 0x00000000 },
    { 0x00007C82, 0x9EA2A2A2, 0xA69A807E, 0x00000000 },
    { 0x00003C42, 0x4242427E, 0x42424242, 0x00000000 },
    { 0x00007C42, 0x42427C42, 0x4242427C, 0x00000000 },
    { 0x00003C42, 0x42404040, 0x4042423C, 0x00000000 },
    { 0x00007844, 0x42424242, 0x42424478, 0x00000000 },
    { 0x00007E40, 0x40407840, 0x4040407E, 0x00000000 },
    { 0x00007E40, 0x40407840, 0x40404040, 0x00000000 },
    { 0x00003C42, 0x4240404E, 0x4242423C, 0x00000000 },
    { 0x00004242, 0x42427E42, 0x42424242, 0x00000000 },
    { 0x00003810, 0x10101010, 0x10101038, 0x00000000 },
    { 0x00000E04, 0x04040404, 0x04444438, 0x00000000 },
    { 0x00004244, 0x48506060, 0x50484442, 0x00000000 },
    { 0x00004040, 0x40404040, 0x4040407E, 0x00000000 },
    { 0x000082C6, 0xAA928282, 0x82828282, 0x00000000 },
    { 0x00004242, 0x4262524A, 0x46424242, 0x00000000 },
    { 0x00003C42, 0x42424242, 0x4242423C, 0x00000000 },
    { 0x00007C42, 0x4242427C, 0x40404040, 0x00000000 },
    { 0x00003C42, 0x42424242, 0x42424A3C, 0x02000000 },
    { 0x00007C42, 0x4242427C, 0x50484442, 0x00000000 },
    { 0x00003C42, 0x40403C02, 0x0242423C, 0x00000000 },
    { 0x0000FE10, 0x10101010, 0x10101010, 0x00000000 },
    { 0x00004242, 0x42424242, 0x4242423C, 0x00000000 },
    { 0x00004242, 0x42424224, 0x24241818, 0x00000000 },
    { 0x00008282, 0x82828282, 0x92AAC682, 0x00000000 },
    { 0x00004242, 0x24241818, 0x24244242, 0x00000000 },
    { 0x00008282, 0x44442810, 0x10101010, 0x00000000 },
    { 0x00007E02, 0x02040810, 0x2040407E, 0x00000000 },
    { 0x00003820, 0x20202020, 0x20202038, 0x00000000 },
    { 0x00004040, 0x20201010, 0x08080404, 0x00000000 },
    { 0x00003808, 0x08080808, 0x08080838, 0x00000000 },
    { 0x00102844, 0x00000000, 0x00000000, 0x00000000 },
    { 0x00000000, 0x00000000, 0x00000000, 0x007E0000 },
    { 0x10080000, 0x00000000, 0x00000000, 0x00000000 },
    { 0x00000000, 0x003C023E, 0x4242423E, 0x00000000 },
    { 0x00004040, 0x407C4242, 0x4242427C, 0x00000000 },
    { 0x00000000, 0x003C4240, 0x4040423C, 0x00000000 },
    { 0x00000202, 0x023E4242, 0x4242423E, 0x00000000 },
    { 0x00000000, 0x003C4242, 0x7E40403C, 0x00000000 },
    { 0x00000E10, 0x107C1010, 0x10101010, 0x00000000 },
    { 0x00000000, 0x003E4242, 0x4242423E, 0x02023C00 },
    { 0x00004040, 0x407C4242, 0x42424242, 0x00000000 },
    { 0x00001010, 0x00301010, 0x10101038, 0x00000000 },
    { 0x00000404, 0x000C0404, 0x04040404, 0x44443800 },
    { 0x00004040, 0x40424448, 0x70484442, 0x00000000 },
    { 0x00003010, 0x10101010, 0x10101038, 0x00000000 },
    { 0x00000000, 0x00FC9292, 0x92929292, 0x00000000 },
    { 0x00000000, 0x007C4242, 0x42424242, 0x00000000 },
    { 0x00000000, 0x003C4242, 0x4242423C, 0x00000000 },
    { 0x00000000, 0x007C4242, 0x4242427C, 0x40404000 },
    { 0x00000000, 0x003E4242, 0x4242423E, 0x02020200 },
    { 0x00000000, 0x005E6040, 0x40404040, 0x00000000 },
    { 0x00000000, 0x003E4040, 0x3C02027C, 0x00000000 },
    { 0x00001010, 0x107C1010, 0x1010100E, 0x00000000 },
    { 0x00000000, 0x00424242, 0x4242423E, 0x00000000 },
    { 0x00000000, 0x00424242, 0x24241818, 0x00000000 },
    { 0x00000000, 0x00828292, 0x9292927C, 0x00000000 },
    { 0x00000000, 0x00424224, 0x18244242, 0x00000000 },
    { 0x00000000, 0x00424242, 0x4242423E, 0x02023C00 },
    { 0x00000000, 0x007E0408, 0x1020407E, 0x00000000 },
    { 0x00000C10, 0x10102010, 0x1010100C, 0x00000000 },
    { 0x00001010, 0x10101010, 0x10101010, 0x00000000 },
    { 0x00003008, 0x08080408, 0x08080830, 0x00000000 },
    { 0x0062928C, 0x00000000, 0x00000000, 0x00000000 },
    { 0x08100000, 0x00000000, 0x00000000, 0x00000000 },
};

static bool
UiFontBlockOn(uint32_t Glyph, int32_t X, int32_t Y)
{
    if (X < 0 || Y < 0)
        return false;

    if (X >= UI_FONT_GLYPH_W || Y >= UI_FONT_GLYPH_H)
        return false;

    uint32_t Rows = UiFontGlyphs[Glyph][(uint32_t)Y / 4];
    uint8_t Row = (uint8_t)(Rows >> (8 * (3 - ((uint32_t)Y % 4))));

    return (Row & (1u << (7 - (uint32_t)X))) != 0;
}

static float
UiFontBlockDistanceSq(float X, float Y, int32_t BlockX, int32_t BlockY)
{
    float MinX = (float)(BlockX * UI_FONT_SDF_SCALE);
    float MinY = (float)(BlockY * UI_FONT_SDF_SCALE);
    float QX = MAX(MinX - X, X - (MinX + (float)UI_FONT_SDF_SCALE));
    float QY = MAX(MinY - Y, Y - (MinY + (float)UI_FONT_SDF_SCALE));
    float MX = MAX(QX, 0.0f);
    float MY = MAX(QY, 0.0f);

    return MX * MX + MY * MY;
}

static void
UiBuildFontAtlas(uint8_t* Pixels, uint32_t Stride)
{
    memset(Pixels, 255, (uint64_t)Stride * UI_FONT_ATLAS_H);

    for (uint32_t Glyph = 0; Glyph < UI_FONT_GLYPH_COUNT; ++Glyph) {
        uint32_t Cell = Glyph * UI_FONT_CELL_W;

        for (uint32_t PY = 0; PY < UI_FONT_CELL_H; ++PY) {
            for (uint32_t PX = 0; PX < UI_FONT_CELL_W; ++PX) {
                float X = (float)PX - (float)UI_FONT_SDF_PAD + 0.5f;
                float Y = (float)PY - (float)UI_FONT_SDF_PAD + 0.5f;
                int32_t BlockX = (int32_t)Floor32(X / (float)UI_FONT_SDF_SCALE);
                int32_t BlockY = (int32_t)Floor32(Y / (float)UI_FONT_SDF_SCALE);
                bool Inside = UiFontBlockOn(Glyph, BlockX, BlockY);
                float Best = 1.0e18f;

                for (int32_t OY = 0; OY < UI_FONT_GLYPH_H; ++OY) {
                    for (int32_t OX = 0; OX < UI_FONT_GLYPH_W; ++OX) {
                        if (UiFontBlockOn(Glyph, OX, OY) == Inside)
                            continue;

                        Best = MIN(Best, UiFontBlockDistanceSq(X, Y, OX, OY));
                    }
                }

                float Distance = Sqrt32(Best);

                if (Inside)
                    Distance = -Distance;

                Distance = CLAMP(Distance, -UI_FONT_SDF_RANGE, UI_FONT_SDF_RANGE);

                float Value = 0.5f + Distance / (2.0f * UI_FONT_SDF_RANGE);
                Pixels[(uint64_t)PY * Stride + Cell + PX] = (uint8_t)(Value * 255.0f + 0.5f);
            }
        }
    }

    uint32_t White = UI_FONT_GLYPH_COUNT * UI_FONT_CELL_W;

    for (uint32_t Y = 0; Y < UI_FONT_CELL_H; ++Y) {
        for (uint32_t X = 0; X < UI_FONT_CELL_W; ++X)
            Pixels[(uint64_t)Y * Stride + White + X] = 255;
    }
}
