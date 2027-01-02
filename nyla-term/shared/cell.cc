static bool
CellColorValid(uint32_t Color)
{
    return Color < CELL_COLOR_COUNT || (Color & ~CELL_RGB_MASK) == CELL_RGB;
}

static uint64_t
CellColors(compact_cell Cell)
{
    return (uint64_t)Cell.Colors[0] | ((uint64_t)Cell.Colors[1] << 16) | ((uint64_t)Cell.Colors[2] << 32);
}

static compact_cell
CellPack(decoded_cell Cell)
{
    uint32_t Width = (Cell.Attrs & Attr_WrapPadding) ? 3 : (Cell.Attrs >> 6) & 3;
    DASSERT(Cell.Codepoint <= 0x10ffff);
    DASSERT(!(Cell.Attrs & ~CELL_FLAG_MASK));
    DASSERT(!(Cell.Attrs & Attr_Wide) || !(Cell.Attrs & (Attr_Continuation | Attr_WrapPadding)));
    DASSERT(!(Cell.Attrs & Attr_Continuation) || !(Cell.Attrs & Attr_WrapPadding));

    bool ColorsValid = CellColorValid(Cell.Fg) && CellColorValid(Cell.Bg);
    DASSERT(ColorsValid);

    uint16_t Attrs = (uint16_t)((Cell.Attrs & CELL_STYLE_MASK) | ((Cell.Attrs & Attr_Invisible) >> 1) | (Width << 6));

    uint64_t Colors;
    if ((Cell.Fg & CELL_RGB) && (Cell.Bg & CELL_RGB)) {
        Attrs |= CELL_PACKED_RGB_PAIR;
        Colors = (Cell.Fg & CELL_RGB_MASK) | ((uint64_t)(Cell.Bg & CELL_RGB_MASK) << 24);
    } else if (Cell.Fg & CELL_RGB) {
        Colors = Cell.Bg | ((uint64_t)Cell.Fg << 9) | CELL_PACKED_RGB_FG;
    } else {
        Colors = Cell.Fg | ((uint64_t)Cell.Bg << 9);
    }

    return compact_cell{Cell.Codepoint, Attrs, {(uint16_t)Colors, (uint16_t)(Colors >> 16), (uint16_t)(Colors >> 32)}};
}

static uint32_t
CellFlags(compact_cell Cell)
{
    uint32_t Width = (Cell.Attrs >> 6) & 3;
    return (Cell.Attrs & CELL_STYLE_MASK) | ((Cell.Attrs << 1) & Attr_Invisible) |
           (Width == 3 ? Attr_WrapPadding : Width << 6);
}

static decoded_cell
CellUnpack(compact_cell Cell)
{
    uint64_t Colors = CellColors(Cell);
    uint32_t Fg, Bg;
    if (Cell.Attrs & CELL_PACKED_RGB_PAIR) {
        Fg = CELL_RGB | ((uint32_t)Colors & CELL_RGB_MASK);
        Bg = CELL_RGB | (uint32_t)(Colors >> 24);
    } else if (Colors & CELL_PACKED_RGB_FG) {
        Fg = (uint32_t)((Colors & ~CELL_PACKED_RGB_FG) >> 9);
        Bg = Colors & 511;
    } else {
        Fg = Colors & 511;
        Bg = (uint32_t)(Colors >> 9);
    }

    return decoded_cell{Cell.Codepoint, Fg, Bg, CellFlags(Cell)};
}
