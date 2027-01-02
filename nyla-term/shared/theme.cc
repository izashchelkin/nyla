static void
InitPalette(uint32_t* Colors)
{
    memcpy(Colors, PaletteAnsi, sizeof(PaletteAnsi));
    for (uint32_t i = 0; i < 216; ++i) {
        uint32_t Levels[3] = {i / 36, i / 6 % 6, i % 6};
        uint32_t Color = 0;
        for (uint32_t Channel = 0; Channel < 3; ++Channel)
            Color = Color << 8 | (Levels[Channel] ? 55 + 40 * Levels[Channel] : 0);

        Colors[16 + i] = Color;
    }

    for (uint32_t i = 0; i < 24; ++i)
        Colors[232 + i] = (8 + 10 * i) * 0x010101u;

    memcpy(Colors + 256, PaletteUi, sizeof(PaletteUi));
}

static uint32_t
PaletteRgb(uint32_t* Palette, uint32_t Color)
{
    bool Valid = CellColorValid(Color);
    DASSERT(Valid);

    return Color & CELL_RGB ? Color & CELL_RGB_MASK : Palette[Color];
}

static uint32_t
PaletteRgba(uint32_t* Palette, uint32_t Color)
{
    Color = PaletteRgb(Palette, Color);
    return 0xff000000u | ((Color & 255) << 16) | (Color & 0xff00) | (Color >> 16);
}

#define THEME_DIRECTORY "nyla-term/themes/1/"
#define THEME_SIZE (CELL_COLOR_COUNT * sizeof(uint32_t))
#define PALETTE_PAYLOAD_SIZE (sizeof(uint32_t) + THEME_SIZE)

static bool
ThemeValid(uint8_t* Data, uint64_t Size)
{
    if (Size != THEME_SIZE)
        return false;

    for (uint32_t i = 0; i < CELL_COLOR_COUNT; ++i) {
        uint32_t Color;
        memcpy(&Color, Data + i * sizeof(Color), sizeof(Color));
        if (Color > CELL_RGB_MASK)
            return false;
    }

    return true;
}

static bool
ThemeAccept(void* Context, uint8_t* Data, uint64_t Size)
{
    if (!ThemeValid(Data, Size))
        return false;

    memcpy(Context, Data, THEME_SIZE);

    return true;
}

static bool
ThemeLoad(alloc* Scratch, uint32_t* Palette, uint32_t Theme)
{
    DASSERT(Theme < COUNT(ThemeNames));
    char Name[64];
    snprintf(Name, sizeof(Name), "%s.theme", ThemeNames[Theme]);

    return ShareFileRead(Scratch, THEME_DIRECTORY, Name, THEME_SIZE + 1, ThemeAccept, Palette);
}

static uint16_t
ThemesAvailable(alloc* Scratch)
{
    uint16_t Mask = 0;
    uint32_t Palette[CELL_COLOR_COUNT];
    for (uint32_t Theme = 0; Theme < COUNT(ThemeNames); ++Theme) {
        if (ThemeLoad(Scratch, Palette, Theme))
            Mask |= (uint16_t)(1u << Theme);
    }

    return Mask;
}

static uint32_t
SettingChoice(const char* Directory, const char* Name, const char** Names, uint32_t Count)
{
    char Value[64];
    uint32_t Size = ReadSettingFile(Directory, Name, Value, sizeof(Value));
    while (Size && (Value[Size - 1] == '\n' || Value[Size - 1] == '\r' || Value[Size - 1] == ' '))
        --Size;

    for (uint32_t i = 0; i < Count; ++i) {
        if (Size == strlen(Names[i]) && !memcmp(Value, Names[i], Size))
            return i + 1;
    }

    return 0;
}

static uint32_t
ThemeSetting(const char* Directory)
{
    return SettingChoice(Directory, "theme", ThemeNames + 1, COUNT(ThemeNames) - 1);
}
