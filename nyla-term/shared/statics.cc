static uint32_t PaletteAnsi[] = {
    0x000000u, 0xcd0000u, 0x00cd00u, 0xcdcd00u, 0x0000eeu, 0xcd00cdu, 0x00cdcdu, 0xe5e5e5u,
    0x7f7f7fu, 0xff0000u, 0x00ff00u, 0xffff00u, 0x5c5cffu, 0xff00ffu, 0x00ffffu, 0xffffffu,
};

static uint32_t PaletteUi[] = {
    0x000000u, 0xffffffu, 0x5f5f00u, 0x875f00u, 0x303030u, 0x5f0000u, 0x1c1c1cu, 0x444444u,
    0xffff00u, 0xff8700u, 0x1c1c1cu, 0x585858u, 0x8a8a8au,
};

static_assert(COUNT(PaletteAnsi) + 216 + 24 + COUNT(PaletteUi) == CELL_COLOR_COUNT);

static const char* ThemeNames[] = {
    "catppuccin-mocha", "catppuccin-latte", "dracula", "gruvbox-dark", "gruvbox-light",
    "nord", "one-dark", "solarized-dark", "solarized-light", "tokyo-night",
};

static_assert(COUNT(ThemeNames) == THEME_COUNT);
static_assert(THEME_COUNT <= 16);
