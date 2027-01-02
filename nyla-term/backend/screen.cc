static uint32_t DecGraphics[] = {0x25c6, 0x2592, 0x2409, 0x240c, 0x240d, 0x240a, 0xb0,   0xb1,
                                 0x2424, 0x240b, 0x2518, 0x2510, 0x250c, 0x2514, 0x253c, 0x23ba,
                                 0x23bb, 0x2500, 0x23bc, 0x23bd, 0x251c, 0x2524, 0x2534, 0x252c,
                                 0x2502, 0x2264, 0x2265, 0x3c0,  0x2260, 0xa3,   0xb7};

static cells
CellsAlloc(alloc* Alloc, uint64_t Size)
{
    uint32_t* Codepoints = PUSH_ALLOC_UNINITIALIZED(Alloc, uint32_t, Size);
    cell_style* Styles = PUSH_ALLOC_UNINITIALIZED(Alloc, cell_style, Size);
    return cells{Codepoints, Styles, Size};
}

static cells
CellsSlice(cells Cells, uint64_t Start, uint64_t Size)
{
    DASSERT(Start <= Cells.Size && Size <= Cells.Size - Start);
    return cells{Cells.Codepoints + Start, Cells.Styles + Start, Size};
}

static compact_cell
CellsGet(cells Cells, uint64_t At)
{
    DASSERT(At < Cells.Size);
    cell_style Style = Cells.Styles[At];
    return compact_cell{Cells.Codepoints[At], Style.Attrs, {Style.Colors[0], Style.Colors[1], Style.Colors[2]}};
}

static void
CellsSet(cells Cells, uint64_t At, compact_cell Cell)
{
    DASSERT(At < Cells.Size);
    Cells.Codepoints[At] = Cell.Codepoint;
    Cells.Styles[At] = cell_style{Cell.Attrs, {Cell.Colors[0], Cell.Colors[1], Cell.Colors[2]}};
}

static void
CellsCopy(cells Dest, cells Source)
{
    DASSERT(Dest.Size == Source.Size);
    memcpy(Dest.Codepoints, Source.Codepoints, Source.Size * sizeof(*Source.Codepoints));
    memcpy(Dest.Styles, Source.Styles, Source.Size * sizeof(*Source.Styles));
}

static compact_cell
ScreenMakeCell(uint32_t Codepoint, uint32_t Fg, uint32_t Bg, uint32_t Attrs)
{
    return CellPack(decoded_cell{Codepoint, Fg, Bg, Attrs});
}

static void
ScreenSetFlags(compact_cell* Cell, uint32_t Flags)
{
    DASSERT(!(Flags & ~CELL_FLAG_MASK));

    uint32_t Width = Flags & Attr_WrapPadding ? 3 : (Flags >> 6) & 3;
    Cell->Attrs = (uint16_t)((Cell->Attrs & ~CELL_PACKED_FLAG_MASK) | (Flags & CELL_STYLE_MASK) |
                             ((Flags & Attr_Invisible) >> 1) | (Width << 6));
}

static void
ScreenFree(screen* Screen)
{
    FreeAlloc(&Screen->ScreenAlloc);
}

static compact_cell
ScreenCurrent(screen* Screen, uint32_t Codepoint, uint32_t Width)
{
    DASSERT(!(Screen->CurAttrs & ~(CELL_STYLE_MASK | Attr_Invisible)));
    DASSERT(!(Width & ~(Attr_Wide | Attr_Continuation)));

    return ScreenMakeCell(Codepoint, Screen->CurFg, Screen->CurBg, Screen->CurAttrs | Width);
}

static uint32_t
ScreenIdx(screen* Screen, uint32_t Col, uint32_t Row)
{
    return Row * Screen->Cols + MinU32(Col, (uint32_t)Screen->Cols - 1);
}

static cells
ScreenRow(screen* Screen, uint32_t Row)
{
    return CellsSlice(Screen->Cells, (uint64_t)Screen->RowMap[(Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0][Row] * Screen->Cols, Screen->Cols);
}

static uint32_t
ScreenHistorySlot(screen* Screen, uint32_t Row)
{
    DASSERT(Row < Screen->ScrollbackCount);

    return (Screen->ScrollbackHead + Screen->ScrollbackCap - Screen->ScrollbackCount + Row) % Screen->ScrollbackCap;
}

static cells
ScreenLine(screen* Screen, uint32_t Line, uint8_t* Wrapped)
{
    if (Line < Screen->ScrollbackCount) {
        uint32_t Slot = ScreenHistorySlot(Screen, Line);
        *Wrapped = Screen->ScrollbackWrapped.Data[Slot];

        return CellsSlice(Screen->Scrollback, (uint64_t)Slot * Screen->Cols, Screen->Cols);
    }

    uint32_t Row = Line - Screen->ScrollbackCount;
    *Wrapped = Screen->ActiveWrapped.Data[Row];

    return ScreenRow(Screen, Row);
}

static cells
ScreenCell(screen* Screen, uint32_t Idx)
{
    return CellsSlice(ScreenRow(Screen, Idx / Screen->Cols), Idx % Screen->Cols, Screen->Cols - Idx % Screen->Cols);
}

static void
ScreenRotateRows(screen* Screen, uint32_t Top, uint32_t Bot, uint32_t Count, bool Up)
{
    uint16_t* Map = Screen->RowMap[(Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0];
    uint16_t Saved[512];
    uint32_t Shift = Bot - Top + 1 - Count;
    memcpy(Saved, Map + (Up ? Top : Bot + 1 - Count), Count * sizeof(uint16_t));

    if (Up)
        memmove(Map + Top, Map + Top + Count, Shift * sizeof(uint16_t));
    else
        memmove(Map + Top + Count, Map + Top, Shift * sizeof(uint16_t));

    memcpy(Map + (Up ? Bot + 1 - Count : Top), Saved, Count * sizeof(uint16_t));
}

static void
ScreenEraseRange(screen* Screen, uint32_t FromIdx, uint32_t ToExclusive)
{
    compact_cell Blank = ScreenMakeCell(0x20, CELL_DEFAULT_FG, Screen->CurBg, 0);
    if (FromIdx < Screen->Cols * Screen->Rows && FromIdx % Screen->Cols &&
        (CellFlags(CellsGet(ScreenCell(Screen, FromIdx), 0)) & Attr_Continuation))
        CellsSet(ScreenCell(Screen, FromIdx - 1), 0, Blank);

    if (ToExclusive < Screen->Cols * Screen->Rows && ToExclusive % Screen->Cols &&
        (CellFlags(CellsGet(ScreenCell(Screen, ToExclusive), 0)) & Attr_Continuation))
        CellsSet(ScreenCell(Screen, ToExclusive), 0, Blank);

    uint32_t End = MinU32(ToExclusive, (uint32_t)Screen->Cols * Screen->Rows);

    while (FromIdx < End) {
        uint32_t Count = MinU32(End - FromIdx, Screen->Cols - FromIdx % Screen->Cols);
        cells Cells = ScreenCell(Screen, FromIdx);
        for (uint32_t i = 0; i < Count; ++i)
            CellsSet(Cells, i, Blank);

        FromIdx += Count;
    }
}

static void
ScreenPushScrollback(screen* Screen, uint32_t SrcRow)
{
    if (Screen->ScrollbackCap == 0)
        return;

    if (Screen->Flags & SCREEN_IN_ALT_SCREEN)
        return;

    ++Screen->HistorySequence;
    cells Dst = CellsSlice(Screen->Scrollback, (uint64_t)Screen->ScrollbackHead * Screen->Cols, Screen->Cols);
    CellsCopy(Dst, ScreenRow(Screen, SrcRow));
    Screen->ScrollbackWrapped.Data[Screen->ScrollbackHead] = Screen->ActiveWrapped.Data[SrcRow];
    Screen->ScrollbackHead = (Screen->ScrollbackHead + 1) % Screen->ScrollbackCap;

    if (Screen->ScrollbackCount < Screen->ScrollbackCap)
        ++Screen->ScrollbackCount;
}

static void
ScreenScrollUp(screen* Screen, bool History)
{
    uint32_t Top = Screen->ScrollTop;
    uint32_t Bot = Screen->ScrollBot;
    if (History && Top == 0)
        ScreenPushScrollback(Screen, Top);

    if (Bot > Top) {
        ScreenRotateRows(Screen, Top, Bot, 1, true);
        for (uint32_t r = Top; r < Bot; ++r)
            Screen->ActiveWrapped.Data[r] = Screen->ActiveWrapped.Data[r + 1];
    }

    Screen->ActiveWrapped.Data[Bot] = 0;
    ScreenEraseRange(Screen, ScreenIdx(Screen, 0, Bot),
                             ScreenIdx(Screen, 0, Bot) + Screen->Cols);
}

static void
ScreenScrollDown(screen* Screen)
{
    uint32_t Top = Screen->ScrollTop;
    uint32_t Bot = Screen->ScrollBot;
    if (Bot > Top) {
        ScreenRotateRows(Screen, Top, Bot, 1, false);
        for (int32_t r = (int32_t)Bot; r > (int32_t)Top; --r)
            Screen->ActiveWrapped.Data[r] = Screen->ActiveWrapped.Data[r - 1];
    }

    Screen->ActiveWrapped.Data[Top] = 0;
    ScreenEraseRange(Screen, ScreenIdx(Screen, 0, Top),
                             ScreenIdx(Screen, 0, Top) + Screen->Cols);
}

static void
ScreenNewline(screen* Screen)
{
    if (Screen->CursorRow == Screen->ScrollBot)
        ScreenScrollUp(Screen, true);
    else if (Screen->CursorRow + 1 < Screen->Rows)
        ++Screen->CursorRow;
}

static uint32_t
ScreenFromIdx256(uint32_t Idx)
{
    if (Idx >= 256)
        Idx = 7;

    return Idx;
}

static void
ScreenEraseWideEdges(screen* Screen, cells Row, uint32_t Width)
{
    compact_cell Blank = ScreenMakeCell(0x20, CELL_DEFAULT_FG, Screen->CurBg, 0);
    if (Screen->CursorCol && (CellFlags(CellsGet(Row, Screen->CursorCol)) & Attr_Continuation))
        CellsSet(Row, Screen->CursorCol - 1, Blank);

    if (Screen->CursorCol + Width < Screen->Cols && (CellFlags(CellsGet(Row, Screen->CursorCol + Width)) & Attr_Continuation))
        CellsSet(Row, Screen->CursorCol + Width, Blank);
}

static void
ScreenRepairWideRow(screen* Screen)
{
    cells Row = ScreenRow(Screen, Screen->CursorRow);
    compact_cell Blank = ScreenMakeCell(0x20, Screen->CurFg, Screen->CurBg, 0);
    for (uint32_t Col = 0; Col < Screen->Cols; ++Col) {
        if ((CellFlags(CellsGet(Row, Col)) & Attr_Wide) &&
            (Col + 1 == Screen->Cols || !(CellFlags(CellsGet(Row, Col + 1)) & Attr_Continuation)))
            CellsSet(Row, Col, Blank);

        if ((CellFlags(CellsGet(Row, Col)) & Attr_Continuation) && (!Col || !(CellFlags(CellsGet(Row, Col - 1)) & Attr_Wide)))
            CellsSet(Row, Col, Blank);
    }
}

static void
ScreenInsertChars(screen* Screen, uint32_t n)
{
    if (n == 0)
        return;

    if (n > Screen->Cols - Screen->CursorCol)
        n = Screen->Cols - Screen->CursorCol;

    cells Row = ScreenRow(Screen, Screen->CursorRow);

    for (int32_t c = (int32_t)Screen->Cols - 1; c >= (int32_t)(Screen->CursorCol + n); --c)
        CellsSet(Row, c, CellsGet(Row, c - n));

    compact_cell Blank = ScreenMakeCell(0x20, Screen->CurFg, Screen->CurBg, Screen->CurAttrs);

    for (uint32_t c = Screen->CursorCol; c < Screen->CursorCol + n; ++c)
        CellsSet(Row, c, Blank);

    ScreenRepairWideRow(Screen);
}

static void
ScreenPutCodepoint(screen* Screen, uint32_t Codepoint)
{
    uint32_t Width = CodepointWidth(Codepoint);
    if (!Width) {
        if (!CodepointAttaches(Codepoint))
            return;

        if (Screen->CursorCol) {
            uint32_t Col = MinI32(Screen->CursorCol, Screen->Cols) - 1;
            cells Row = ScreenRow(Screen, Screen->CursorRow);
            compact_cell Cell = CellsGet(Row, Col);
            if ((CellFlags(Cell) & Attr_Continuation) && Col)
                Cell = CellsGet(Row, --Col);

            Cell.Codepoint = CodepointAttach(Cell.Codepoint, Codepoint);
            CellsSet(Row, Col, Cell);
        }

        return;
    }

    if (Screen->CursorCol >= Screen->Cols ||
        (Width == 2 && Screen->CursorCol + 1 >= Screen->Cols && ((Screen->Flags & SCREEN_AUTO_WRAP) != 0) && Screen->Cols > 1)) {
        if (Screen->Flags & SCREEN_AUTO_WRAP) {
            if (Screen->CursorCol < Screen->Cols) {
                cells Row = ScreenRow(Screen, Screen->CursorRow);
                compact_cell Cell = CellsGet(Row, Screen->CursorCol);
                compact_cell Blank = ScreenMakeCell(0x20, CELL_DEFAULT_FG, CELL_DEFAULT_BG, 0);
                if (!memcmp(&Cell, &Blank, sizeof(Blank))) {
                    ScreenSetFlags(&Cell, Attr_WrapPadding);
                    CellsSet(Row, Screen->CursorCol, Cell);
                }
            }

            Screen->ActiveWrapped.Data[Screen->CursorRow] = 1;
            Screen->CursorCol = 0;
            ScreenNewline(Screen);
        } else {
            Screen->CursorCol = Screen->Cols - 1;
        }
    }

    if (Width == 2 && (Screen->Cols == 1 || Screen->CursorCol + 1 >= Screen->Cols)) {
        Codepoint = 0xfffd;
        Width = 1;
    }

    if (Screen->Flags & SCREEN_INSERT_MODE)
        ScreenInsertChars(Screen, Width);

    cells Row = ScreenRow(Screen, Screen->CursorRow);
    ScreenEraseWideEdges(Screen, Row, Width);
    CellsSet(Row, Screen->CursorCol, ScreenCurrent(Screen, Codepoint, Width == 2 ? Attr_Wide : 0));
    if (Width == 2)
        CellsSet(Row, Screen->CursorCol + 1, ScreenCurrent(Screen, 0, Attr_Continuation));

    Screen->CursorCol += Width;
}

static uint32_t
ScreenGetParam(screen* Screen, uint32_t i, uint32_t Dflt)
{
    if (i >= Screen->ParamCount || i >= MAX_CSI_PARAMS)
        return Dflt;

    if (Screen->Params[i] == 0xFFFFFFFFu || Screen->Params[i] == 0)
        return Dflt;

    return Screen->Params[i];
}

static void
ScreenApplySgr(screen* Screen)
{
    uint32_t i = 0;
    if (Screen->ParamCount == 0) {
        Screen->CurFg = CELL_DEFAULT_FG;
        Screen->CurBg = CELL_DEFAULT_BG;
        Screen->CurAttrs = 0;
        return;
    }

    while (i < Screen->ParamCount) {
        uint32_t p = ScreenGetParam(Screen, i, 0);
        uint32_t End = i + 1;
        while (End < Screen->ParamCount && ((Screen->Flags & (SCREEN_SUBPARAM << (End))) != 0))
            ++End;
        if (End > i + 1) {
            if (p == 4) {
                if (Screen->Params[i + 1] == 0)
                    Screen->CurAttrs &= ~Attr_Underline;
                else
                    Screen->CurAttrs |= Attr_Underline;
            } else if (p == 38 || p == 48) {
                uint32_t Mode = ScreenGetParam(Screen, i + 1, 0);
                uint32_t Color = 0;
                bool Valid = false;

                if (Mode == 5 && End == i + 3) {
                    Color = ScreenFromIdx256(ScreenGetParam(Screen, i + 2, 0));
                    Valid = true;
                } else if (Mode == 2 && (End == i + 5 || End == i + 6)) {
                    if (End == i + 5 || ScreenGetParam(Screen, i + 2, 0) == 0) {
                        uint32_t First = End - 3;
                        Color = CELL_RGB | (MinU32(ScreenGetParam(Screen, First, 0), 255u) << 16) |
                                (MinU32(ScreenGetParam(Screen, First + 1, 0), 255u) << 8) |
                                MinU32(ScreenGetParam(Screen, First + 2, 0), 255u);
                        Valid = true;
                    }
                }

                if (Valid) {
                    if (p == 38)
                        Screen->CurFg = Color;
                    else
                        Screen->CurBg = Color;
                }
            }

            i = End;
            continue;
        }

        if (p == 0) {
            Screen->CurFg = CELL_DEFAULT_FG;
            Screen->CurBg = CELL_DEFAULT_BG;
            Screen->CurAttrs = 0;
            ++i;
        } else if (p == 1) {
            Screen->CurAttrs |= Attr_Bold;
            ++i;
        } else if (p == 2) {
            Screen->CurAttrs |= Attr_Dim;
            ++i;
        } else if (p == 3) {
            Screen->CurAttrs |= Attr_Italic;
            ++i;
        } else if (p == 4) {
            Screen->CurAttrs |= Attr_Underline;
            ++i;
        } else if (p == 7) {
            Screen->CurAttrs |= Attr_Reverse;
            ++i;
        } else if (p == 9) {
            Screen->CurAttrs |= Attr_Strike;
            ++i;
        } else if (p == 8) {
            Screen->CurAttrs |= Attr_Invisible;
            ++i;
        } else if (p == 22) {
            Screen->CurAttrs &= ~(Attr_Bold | Attr_Dim);
            ++i;
        } else if (p == 23) {
            Screen->CurAttrs &= ~Attr_Italic;
            ++i;
        } else if (p == 24) {
            Screen->CurAttrs &= ~Attr_Underline;
            ++i;
        } else if (p == 27) {
            Screen->CurAttrs &= ~Attr_Reverse;
            ++i;
        } else if (p == 29) {
            Screen->CurAttrs &= ~Attr_Strike;
            ++i;
        } else if (p == 28) {
            Screen->CurAttrs &= ~Attr_Invisible;
            ++i;
        } else if (p >= 30 && p <= 37) {
            Screen->CurFg = ScreenFromIdx256(p - 30);
            ++i;
        } else if (p == 38 || p == 48 || p == 58) {
            uint32_t Mode = ScreenGetParam(Screen, i + 1, 0);
            uint32_t Count = Mode == 5 ? 3 : Mode == 2 ? 5 : 2;
            if (i + Count <= Screen->ParamCount && (Mode == 5 || Mode == 2)) {
                uint32_t Color =
                    Mode == 5 ? ScreenFromIdx256(ScreenGetParam(Screen, i + 2, 0))
                              : CELL_RGB | (MinU32(ScreenGetParam(Screen, i + 2, 0), 255u) << 16) |
                                (MinU32(ScreenGetParam(Screen, i + 3, 0), 255u) << 8) |
                                MinU32(ScreenGetParam(Screen, i + 4, 0), 255u);
                if (p == 38)
                    Screen->CurFg = Color;
                else if (p == 48)
                    Screen->CurBg = Color;
            }

            i += Count;
        } else if (p == 39) {
            Screen->CurFg = CELL_DEFAULT_FG;
            ++i;
        } else if (p >= 40 && p <= 47) {
            Screen->CurBg = ScreenFromIdx256(p - 40);
            ++i;
        } else if (p == 49) {
            Screen->CurBg = CELL_DEFAULT_BG;
            ++i;
        } else if (p >= 90 && p <= 97) {
            Screen->CurFg = ScreenFromIdx256(8 + (p - 90));
            ++i;
        } else if (p >= 100 && p <= 107) {
            Screen->CurBg = ScreenFromIdx256(8 + (p - 100));
            ++i;
        } else {
            ++i;
        }
    }
}

static void
ScreenSaveCursor(screen* Screen)
{
    uint32_t Slot = ((Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0) ? 1 : 0;
    Screen->SavedCursorCol[Slot] = Screen->CursorCol;
    Screen->SavedCursorRow[Slot] = Screen->CursorRow;
    Screen->SavedFg[Slot] = Screen->CurFg;
    Screen->SavedBg[Slot] = Screen->CurBg;
    Screen->SavedAttrs[Slot] = Screen->CurAttrs;
    SET_FLAG(Screen->Flags, SCREEN_SAVED_ORIGIN << (Slot), ((Screen->Flags & SCREEN_ORIGIN_MODE) != 0));
    memcpy(Screen->SavedCharsets[Slot], Screen->Charsets, sizeof(Screen->Charsets));
    Screen->SavedActiveCharset[Slot] = Screen->ActiveCharset;
}

static void
ScreenRestoreCursor(screen* Screen)
{
    uint32_t Slot = ((Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0) ? 1 : 0;
    Screen->CursorCol = MinI32(Screen->SavedCursorCol[Slot], Screen->Cols);
    Screen->CursorRow = MinI32(Screen->SavedCursorRow[Slot], Screen->Rows - 1);
    Screen->CurFg = Screen->SavedFg[Slot];
    Screen->CurBg = Screen->SavedBg[Slot];
    Screen->CurAttrs = Screen->SavedAttrs[Slot];
    SET_FLAG(Screen->Flags, SCREEN_ORIGIN_MODE, ((Screen->Flags & (SCREEN_SAVED_ORIGIN << (Slot))) != 0));
    memcpy(Screen->Charsets, Screen->SavedCharsets[Slot], sizeof(Screen->Charsets));
    Screen->ActiveCharset = Screen->SavedActiveCharset[Slot];
}

static void
ScreenSetAltScreen(screen* Screen, bool Set)
{
    if (((Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0) != Set)
        ++Screen->HistoryEpoch;

    SET_FLAG(Screen->Flags, SCREEN_IN_ALT_SCREEN, Set);
    Screen->Cells = Set ? Screen->Alt : Screen->Primary;
    Screen->ActiveWrapped = Set ? Screen->AltWrapped : Screen->PrimaryWrapped;
}

static void
ScreenEnterAltScreen(screen* Screen)
{
    if (Screen->Flags & SCREEN_IN_ALT_SCREEN)
        return;

    ScreenSaveCursor(Screen);
    Screen->SavedCursorCol[1] = 0;
    Screen->SavedCursorRow[1] = 0;
    Screen->SavedFg[1] = CELL_DEFAULT_FG;
    Screen->SavedBg[1] = CELL_DEFAULT_BG;
    Screen->SavedAttrs[1] = 0;
    ScreenSetAltScreen(Screen, true);

    for (uint32_t r = 0; r < Screen->Rows; ++r)
        Screen->ActiveWrapped.Data[r] = 0;
    ScreenEraseRange(Screen, 0, Screen->Cols * Screen->Rows);
    Screen->CursorCol = 0;
    Screen->CursorRow = 0;
}

static void
ScreenLeaveAltScreen(screen* Screen)
{
    if (!(Screen->Flags & SCREEN_IN_ALT_SCREEN))
        return;

    ScreenSetAltScreen(Screen, false);
    ScreenRestoreCursor(Screen);
}

static void
ScreenDeleteChars(screen* Screen, uint32_t n)
{
    if (n == 0)
        return;

    if (n > Screen->Cols - Screen->CursorCol)
        n = Screen->Cols - Screen->CursorCol;

    cells Row = ScreenRow(Screen, Screen->CursorRow);

    for (uint32_t c = Screen->CursorCol; c + n < Screen->Cols; ++c)
        CellsSet(Row, c, CellsGet(Row, c + n));

    compact_cell Blank = ScreenMakeCell(0x20, Screen->CurFg, Screen->CurBg, Screen->CurAttrs);

    for (uint32_t c = Screen->Cols - n; c < Screen->Cols; ++c)
        CellsSet(Row, c, Blank);

    ScreenRepairWideRow(Screen);
}

static void
ScreenInsertLines(screen* Screen, uint32_t n)
{
    if (n == 0)
        return;

    if (Screen->CursorRow < Screen->ScrollTop || Screen->CursorRow > Screen->ScrollBot)
        return;

    uint32_t RegionRows = Screen->ScrollBot - Screen->CursorRow + 1;
    if (n > RegionRows)
        n = RegionRows;

    uint32_t Shift = RegionRows - n;
    if (Shift > 0) {
        ScreenRotateRows(Screen, Screen->CursorRow, Screen->ScrollBot, n, false);
        for (int32_t r = (int32_t)Screen->ScrollBot; r >= (int32_t)(Screen->CursorRow + n); --r)
            Screen->ActiveWrapped.Data[r] = Screen->ActiveWrapped.Data[r - n];
    }

    for (uint32_t r = Screen->CursorRow; r < Screen->CursorRow + n; ++r)
        Screen->ActiveWrapped.Data[r] = 0;
    ScreenEraseRange(Screen, ScreenIdx(Screen, 0, Screen->CursorRow),
                             ScreenIdx(Screen, 0, Screen->CursorRow) + n * Screen->Cols);
}

static void
ScreenDeleteLines(screen* Screen, uint32_t n)
{
    if (n == 0)
        return;

    if (Screen->CursorRow < Screen->ScrollTop || Screen->CursorRow > Screen->ScrollBot)
        return;

    uint32_t RegionRows = Screen->ScrollBot - Screen->CursorRow + 1;
    if (n > RegionRows)
        n = RegionRows;

    uint32_t Shift = RegionRows - n;
    if (Shift > 0) {
        ScreenRotateRows(Screen, Screen->CursorRow, Screen->ScrollBot, n, true);
        for (uint32_t r = Screen->CursorRow; r + n <= Screen->ScrollBot; ++r)
            Screen->ActiveWrapped.Data[r] = Screen->ActiveWrapped.Data[r + n];
    }

    for (uint32_t r = Screen->ScrollBot + 1 - n; r <= Screen->ScrollBot; ++r)
        Screen->ActiveWrapped.Data[r] = 0;
    ScreenEraseRange(Screen, ScreenIdx(Screen, 0, Screen->ScrollBot + 1 - n),
                             ScreenIdx(Screen, 0, Screen->ScrollBot + 1 - n) + n * Screen->Cols);
}

static void
ScreenEraseChars(screen* Screen, uint32_t n)
{
    if (n == 0)
        return;

    if (n > Screen->Cols - Screen->CursorCol)
        n = Screen->Cols - Screen->CursorCol;

    uint32_t Start = ScreenIdx(Screen, Screen->CursorCol, Screen->CursorRow);
    ScreenEraseRange(Screen, Start, Start + n);
}

static uint32_t
ScreenColorReply(char* Buffer, uint32_t Capacity, uint32_t Command, uint32_t Color, bool Bell)
{
    int Length = snprintf(Buffer, Capacity, "\x1b]%u;rgb:%04x/%04x/%04x%s", Command, (Color & 255) * 257,
                          ((Color >> 8) & 255) * 257, ((Color >> 16) & 255) * 257, Bell ? "\x07" : "\x1b\\");
    return Length > 0 && (uint32_t)Length < Capacity ? (uint32_t)Length : 0;
}

static void
ScreenDispatchOsc(screen* Screen, bool Bell)
{
    if (((Screen->Flags & SCREEN_OSC_OVERFLOW) != 0) || Screen->OscSize < 2) {
        Screen->OscSize = 0;
        return;
    }

    uint32_t p = 0;
    uint32_t i = 0;
    while (i < Screen->OscSize && Screen->Osc[i] >= '0' && Screen->Osc[i] <= '9') {
        p = MinU32(p * 10 + (Screen->Osc[i] - '0'), 1000u);
        ++i;
    }

    if (i < Screen->OscSize && Screen->Osc[i] == ';') {
        ++i;
        if (p == 10 || p == 11) {
            while (p <= 11 && i < Screen->OscSize) {
                if (Screen->Osc[i++] != '?' || (i < Screen->OscSize && Screen->Osc[i] != ';'))
                    break;

                char Reply[64];
                uint32_t Length = ScreenColorReply(Reply, sizeof(Reply), p,
                                                           PaletteRgba(Screen->Palette, p == 10 ? CELL_DEFAULT_FG : CELL_DEFAULT_BG), Bell);
                if (Length <= REPLY_CAPACITY - Screen->ReplySize) {
                    memcpy(Screen->Reply + Screen->ReplySize, Reply, Length);
                    Screen->ReplySize += Length;
                }

                ++p;
                ++i;
            }
        }
    }

    Screen->OscSize = 0;
}

static void
ScreenDispatchPrivateMode(screen* Screen, bool Set)
{
    for (uint32_t i = 0; i < Screen->ParamCount; ++i) {
        uint32_t p = ScreenGetParam(Screen, i, 0);
        switch (p) {
        case 1: {
            SET_FLAG(Screen->Flags, SCREEN_APPLICATION_CURSOR_KEYS, Set);
        } break;

        case 6: {
            SET_FLAG(Screen->Flags, SCREEN_ORIGIN_MODE, Set);
            Screen->CursorCol = 0;
            Screen->CursorRow = Set ? Screen->ScrollTop : 0;
        } break;

        case 25: {
            SET_FLAG(Screen->Flags, SCREEN_CURSOR_VISIBLE, Set);
        } break;

        case 47:
        case 1047: {
            if (p == 1047 && !Set && ((Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0)) {
                ScreenEraseRange(Screen, 0, Screen->Cols * Screen->Rows);
                memset(Screen->ActiveWrapped.Data, 0, Screen->Rows);
            }

            ScreenSetAltScreen(Screen, Set);
        } break;

        case 1048: {
            if (Set)
                ScreenSaveCursor(Screen);
            else
                ScreenRestoreCursor(Screen);
        } break;

        case 1049: {
            if (Set)
                ScreenEnterAltScreen(Screen);
            else
                ScreenLeaveAltScreen(Screen);
        } break;

        case 1000: {
            Screen->MouseMode = Set ? MouseMode_Normal : MouseMode_None;
        } break;

        case 1002: {
            Screen->MouseMode = Set ? MouseMode_ButtonEvent : MouseMode_None;
        } break;

        case 1003: {
            Screen->MouseMode = Set ? MouseMode_AnyEvent : MouseMode_None;
        } break;

        case 1005: {
            Screen->MouseFormat = Set ? MouseFormat_Utf8 : MouseFormat_Default;
        } break;

        case 1006: {
            Screen->MouseFormat = Set ? MouseFormat_Sgr : MouseFormat_Default;
        } break;

        case 1015: {
            Screen->MouseFormat = Set ? MouseFormat_Urxvt : MouseFormat_Default;
        } break;

        case 1004: {
            SET_FLAG(Screen->Flags, SCREEN_FOCUS_REPORTING, Set);
        } break;

        case 2004: {
            SET_FLAG(Screen->Flags, SCREEN_BRACKETED_PASTE, Set);
        } break;

        case 9001: {
            SET_FLAG(Screen->Flags, SCREEN_WIN32_INPUT, Set);
        } break;

        case 7: {
            SET_FLAG(Screen->Flags, SCREEN_AUTO_WRAP, Set);
        } break;

        case 12: {
        } break;

        default: {
        } break;
        }
    }
}

static void
ScreenDispatchCsi(screen* Screen, uint8_t Final)
{
    if ((Final == 'J' && ScreenGetParam(Screen, 0, 0) > 3) ||
        (Final == 'K' && ScreenGetParam(Screen, 0, 0) > 2))
        return;

    if (!Screen->CsiIntermediate && strchr("@ABCDEFGHJKLMPSTXdfrsu", Final))
        Screen->CursorCol = MinI32(Screen->CursorCol, Screen->Cols - 1);

    if (Screen->CsiIntermediate && !(Screen->CsiIntermediate == ' ' && Final == 'q'))
        return;

    switch (Final) {
    case 'h':
    case 'l': {
        for (uint32_t i = 0; i < Screen->ParamCount; ++i) {
            if (ScreenGetParam(Screen, i, 0) == 4)
                SET_FLAG(Screen->Flags, SCREEN_INSERT_MODE, Final == 'h');
        }
    } break;

    case 'A':
    case 'F': {
        uint32_t n = ScreenGetParam(Screen, 0, 1);
        uint32_t Top = Screen->CursorRow >= Screen->ScrollTop ? Screen->ScrollTop : 0;
        Screen->CursorRow -= MinU32(n, Screen->CursorRow - Top);

        if (Final == 'F')
            Screen->CursorCol = 0;
    } break;

    case 'B':
    case 'E': {
        uint32_t n = ScreenGetParam(Screen, 0, 1);
        uint32_t Bottom = Screen->CursorRow <= Screen->ScrollBot ? Screen->ScrollBot : Screen->Rows - 1;
        Screen->CursorRow += MinU32(n, Bottom - Screen->CursorRow);

        if (Final == 'E')
            Screen->CursorCol = 0;
    } break;

    case 'C': {
        uint32_t n = ScreenGetParam(Screen, 0, 1);
        Screen->CursorCol = MinU32((uint32_t)Screen->CursorCol + n, (uint32_t)Screen->Cols - 1);
    } break;

    case 'D': {
        uint32_t n = ScreenGetParam(Screen, 0, 1);
        Screen->CursorCol = (n >= Screen->CursorCol) ? 0 : Screen->CursorCol - n;
    } break;

    case 'H':
    case 'f': {
        uint32_t Row = ScreenGetParam(Screen, 0, 1);
        uint32_t Col = ScreenGetParam(Screen, 1, 1);
        uint32_t Top = ((Screen->Flags & SCREEN_ORIGIN_MODE) != 0) ? Screen->ScrollTop : 0;
        uint32_t Bottom = ((Screen->Flags & SCREEN_ORIGIN_MODE) != 0) ? Screen->ScrollBot : Screen->Rows - 1;
        Screen->CursorRow = Top + MinU32(Row - 1, Bottom - Top);
        Screen->CursorCol = MinU32((Col > 0) ? Col - 1 : 0, (uint32_t)Screen->Cols - 1);

        if (Screen->CursorRow >= Screen->Rows)
            Screen->CursorRow = Screen->Rows - 1;
    } break;

    case 'J': {
        uint32_t n = ScreenGetParam(Screen, 0, 0);
        if (n == 0) {
            ScreenEraseRange(Screen, ScreenIdx(Screen, Screen->CursorCol, Screen->CursorRow),
                                     Screen->Cols * Screen->Rows);
            for (uint32_t r = Screen->CursorRow; r < Screen->Rows; ++r)
                Screen->ActiveWrapped.Data[r] = 0;
        } else if (n == 1) {
            ScreenEraseRange(Screen, 0, ScreenIdx(Screen, Screen->CursorCol, Screen->CursorRow) + 1);
            for (uint32_t r = 0; r <= Screen->CursorRow && r < Screen->Rows; ++r)
                Screen->ActiveWrapped.Data[r] = 0;
        } else if (n == 2) {
            ScreenEraseRange(Screen, 0, Screen->Cols * Screen->Rows);
            for (uint32_t r = 0; r < Screen->Rows; ++r)
                Screen->ActiveWrapped.Data[r] = 0;
        } else if (n == 3 && !(Screen->Flags & SCREEN_IN_ALT_SCREEN)) {
            ++Screen->HistoryEpoch;
            Screen->ScrollbackCount = 0;
            Screen->ScrollbackHead = 0;
        }
    } break;

    case 'K': {
        uint32_t n = ScreenGetParam(Screen, 0, 0);
        uint32_t LineStart = ScreenIdx(Screen, 0, Screen->CursorRow);
        if (n == 0)
            ScreenEraseRange(Screen, ScreenIdx(Screen, Screen->CursorCol, Screen->CursorRow),
                                     LineStart + Screen->Cols);
        else if (n == 1)
            ScreenEraseRange(Screen, LineStart,
                                     ScreenIdx(Screen, Screen->CursorCol, Screen->CursorRow) + 1);
        else if (n == 2)
            ScreenEraseRange(Screen, LineStart, LineStart + Screen->Cols);
        else
            break;

        Screen->ActiveWrapped.Data[Screen->CursorRow] = 0;
    } break;

    case '@': {
        ScreenInsertChars(Screen, ScreenGetParam(Screen, 0, 1));
    } break;

    case 'P': {
        ScreenDeleteChars(Screen, ScreenGetParam(Screen, 0, 1));
    } break;

    case 'L': {
        ScreenInsertLines(Screen, ScreenGetParam(Screen, 0, 1));
    } break;

    case 'M': {
        ScreenDeleteLines(Screen, ScreenGetParam(Screen, 0, 1));
    } break;

    case 'X': {
        ScreenEraseChars(Screen, ScreenGetParam(Screen, 0, 1));
    } break;

    case 'g': {
        uint32_t Mode = ScreenGetParam(Screen, 0, 0);
        if (Mode == 0)
            Screen->Tabs[MinI32(Screen->CursorCol, Screen->Cols - 1)] = 0;
        else if (Mode == 3)
            memset(Screen->Tabs, 0, MAX_COLS);
    } break;

    case 'I':
    case 'Z': {
        uint32_t n = MinU32(ScreenGetParam(Screen, 0, 1), (uint32_t)Screen->Cols);
        Screen->CursorCol = MinI32(Screen->CursorCol, Screen->Cols - 1);
        while (n--) {
            if (Final == 'I') {
                do {
                    Screen->CursorCol = MinI32(Screen->CursorCol + 1, Screen->Cols - 1);
                } while (Screen->CursorCol + 1 < Screen->Cols && !Screen->Tabs[Screen->CursorCol]);
            } else {
                do {
                    Screen->CursorCol -= Screen->CursorCol != 0;
                } while (Screen->CursorCol && !Screen->Tabs[Screen->CursorCol]);
            }
        }
    } break;

    case 'G': {
        uint32_t Col = ScreenGetParam(Screen, 0, 1);
        Screen->CursorCol = MinU32((Col > 0) ? Col - 1 : 0, (uint32_t)Screen->Cols - 1);
    } break;

    case 'd': {
        uint32_t Row = ScreenGetParam(Screen, 0, 1);
        uint32_t Top = ((Screen->Flags & SCREEN_ORIGIN_MODE) != 0) ? Screen->ScrollTop : 0;
        uint32_t Bottom = ((Screen->Flags & SCREEN_ORIGIN_MODE) != 0) ? Screen->ScrollBot : Screen->Rows - 1;
        Screen->CursorRow = Top + MinU32(Row - 1, Bottom - Top);
        if (Screen->CursorRow >= Screen->Rows)
            Screen->CursorRow = Screen->Rows - 1;
    } break;

    case 'S': {
        uint32_t n = MinU32(ScreenGetParam(Screen, 0, 1), (uint32_t)(Screen->ScrollBot - Screen->ScrollTop + 1));
        for (uint32_t i = 0; i < n; ++i)
            ScreenScrollUp(Screen, false);
    } break;

    case 'T': {
        uint32_t n = MinU32(ScreenGetParam(Screen, 0, 1), (uint32_t)(Screen->ScrollBot - Screen->ScrollTop + 1));
        for (uint32_t k = 0; k < n; ++k)
            ScreenScrollDown(Screen);
    } break;

    case 'm': {
        if (!Screen->CsiIntermediate)
            ScreenApplySgr(Screen);
    } break;

    case 'r': {
        uint32_t Top = ScreenGetParam(Screen, 0, 1);
        uint32_t Bot = ScreenGetParam(Screen, 1, Screen->Rows);
        if (Top < 1)
            Top = 1;

        if (Bot > Screen->Rows)
            Bot = Screen->Rows;

        if (Top >= Bot)
            break;

        Screen->ScrollTop = Top - 1;
        Screen->ScrollBot = Bot - 1;
        Screen->CursorCol = 0;
        Screen->CursorRow = ((Screen->Flags & SCREEN_ORIGIN_MODE) != 0) ? Screen->ScrollTop : 0;
    } break;

    case 's': {
        ScreenSaveCursor(Screen);
    } break;

    case 'u': {
        ScreenRestoreCursor(Screen);
    } break;

    case 'c': {
        if (ScreenGetParam(Screen, 0, 0) != 0)
            break;

        byteview Reply = "\x1b[?1;2c"_s;
        for (uint64_t k = 0; k < Reply.Size; ++k) {
            if (Screen->ReplySize < REPLY_CAPACITY)
                Screen->Reply[Screen->ReplySize++] = Reply.Data[k];
        }
    } break;

    case 'n': {
        uint32_t p = ScreenGetParam(Screen, 0, 0);
        if (p == 5) {
            byteview Reply = "\x1b[0n"_s;
            for (uint64_t k = 0; k < Reply.Size; ++k) {
                if (Screen->ReplySize < REPLY_CAPACITY)
                    Screen->Reply[Screen->ReplySize++] = Reply.Data[k];
            }
        } else if (p == 6) {
            uint8_t Buf[32];
            uint32_t Top = ((Screen->Flags & SCREEN_ORIGIN_MODE) != 0) ? Screen->ScrollTop : 0;
            uint64_t Len = snprintf((char*)Buf, sizeof(Buf), "\x1b[%u;%uR", Screen->CursorRow - MinU32((uint32_t)Screen->CursorRow, Top) + 1,
                                    MinI32(Screen->CursorCol, Screen->Cols - 1) + 1);
            for (uint64_t k = 0; k < Len; ++k) {
                if (Screen->ReplySize < REPLY_CAPACITY)
                    Screen->Reply[Screen->ReplySize++] = Buf[k];
            }
        }
    } break;

    case 't': {
    } break;

    case 'q': {
        if (Screen->CsiIntermediate != ' ')
            break;

        uint32_t p = ScreenGetParam(Screen, 0, 1);
        if (p <= 1)
            Screen->CursorStyle = Cursor_BlinkingBlock;
        else if (p == 2)
            Screen->CursorStyle = Cursor_SteadyBlock;
        else if (p == 3)
            Screen->CursorStyle = Cursor_BlinkingUnderline;
        else if (p == 4)
            Screen->CursorStyle = Cursor_SteadyUnderline;
        else if (p == 5)
            Screen->CursorStyle = Cursor_BlinkingBar;
        else if (p == 6)
            Screen->CursorStyle = Cursor_SteadyBar;
    } break;

    default: {
        if (Screen->CsiIntermediate)
            break;
    } break;
    }
}

static void
ScreenResetCsi(screen* Screen)
{
    Screen->ParamCount = 0;
    Screen->Flags &= ~(SCREEN_PARAM_HAS_DIGITS);
    Screen->CsiPrefix = 0;
    Screen->CsiIntermediate = 0;

    for (uint32_t i = 0; i < MAX_CSI_PARAMS; ++i) {
        Screen->Params[i] = 0xFFFFFFFFu;
        Screen->Flags &= ~(SCREEN_SUBPARAM << (i));
    }
}

static void
ScreenHandleControl(screen* Screen, uint8_t Byte)
{
    switch (Byte) {
    case 0x0e: {
        Screen->ActiveCharset = 1;
    } break;

    case 0x0f: {
        Screen->ActiveCharset = 0;
    } break;

    case 0x07: {
    } break;

    case 0x08: {
        if (Screen->CursorCol > 0) {
            --Screen->CursorCol;
        } else if (Screen->CursorRow > 0 && Screen->ActiveWrapped.Data[Screen->CursorRow - 1]) {
            --Screen->CursorRow;
            Screen->CursorCol = Screen->Cols - 1;
        }
    } break;

    case 0x09: {
        Screen->CursorCol = MinI32(Screen->CursorCol, Screen->Cols - 1);
        do {
            Screen->CursorCol = MinI32(Screen->CursorCol + 1, Screen->Cols - 1);
        } while (Screen->CursorCol + 1 < Screen->Cols && !Screen->Tabs[Screen->CursorCol]);
    } break;

    case 0x0A:
    case 0x0B:
    case 0x0C: {
        ScreenNewline(Screen);
    } break;

    case 0x0D: {
        Screen->CursorCol = 0;
    } break;

    default: {
    } break;
    }
}

static void
ScreenStepGround(screen* Screen, uint8_t Byte)
{
    if (Byte == 0x1B) {
        Screen->State = Parser_Esc;
        Screen->Utf8Need = 0;
        return;
    }

    if (Byte < 0x20 || Byte == 0x7F) {
        ScreenHandleControl(Screen, Byte);
        Screen->Utf8Need = 0;
        return;
    }

    if (Screen->Utf8Need > 0) {
        if ((Byte & 0xC0) != 0x80) {
            Screen->Utf8Need = 0;
            ScreenPutCodepoint(Screen, '?');

        } else {
            Screen->Utf8Cp = (Screen->Utf8Cp << 6) | (Byte & 0x3Fu);
            --Screen->Utf8Need;
            if (Screen->Utf8Need == 0)
                ScreenPutCodepoint(Screen, Screen->Utf8Cp >= Screen->Utf8Min && Screen->Utf8Cp <= 0x10ffff &&
                                                           !(Screen->Utf8Cp >= 0xd800 && Screen->Utf8Cp <= 0xdfff)
                                                       ? Screen->Utf8Cp
                                                       : 0xfffd);

            return;
        }
    }

    if (Byte < 0x80) {
        ScreenPutCodepoint(Screen, Screen->Charsets[Screen->ActiveCharset] && Byte >= 0x60 && Byte <= 0x7e
                                               ? DecGraphics[Byte - 0x60]
                                               : Byte);
    } else if ((Byte & 0xE0) == 0xC0) {
        Screen->Utf8Cp = Byte & 0x1Fu;
        Screen->Utf8Need = 1;
        Screen->Utf8Min = 0x80;
    } else if ((Byte & 0xF0) == 0xE0) {
        Screen->Utf8Cp = Byte & 0x0Fu;
        Screen->Utf8Need = 2;
        Screen->Utf8Min = 0x800;
    } else if ((Byte & 0xF8) == 0xF0) {
        Screen->Utf8Cp = Byte & 0x07u;
        Screen->Utf8Need = 3;
        Screen->Utf8Min = 0x10000;
    } else {
        ScreenPutCodepoint(Screen, '?');
    }
}

static void
ScreenAllocBuffers(screen* Screen, uint32_t PrimaryCopiedRows)
{
    DASSERT(PrimaryCopiedRows <= Screen->Rows);
    uint32_t Total = Screen->Cols * Screen->Rows;
    Screen->Primary = CellsAlloc(&Screen->ScreenAlloc, Total);
    Screen->Alt = CellsAlloc(&Screen->ScreenAlloc, Total);

    compact_cell Blank = ScreenMakeCell(0x20, CELL_DEFAULT_FG, CELL_DEFAULT_BG, 0);
    for (uint32_t i = PrimaryCopiedRows * Screen->Cols; i < Total; ++i)
        CellsSet(Screen->Primary, i, Blank);
    for (uint32_t i = 0; i < Total; ++i)
        CellsSet(Screen->Alt, i, Blank);

    Screen->PrimaryWrapped = byteview{PUSH_ALLOC_UNINITIALIZED(&Screen->ScreenAlloc, uint8_t, Screen->Rows), Screen->Rows};
    Screen->AltWrapped = byteview{PUSH_ALLOC_UNINITIALIZED(&Screen->ScreenAlloc, uint8_t, Screen->Rows), Screen->Rows};
    for (uint32_t r = 0; r < Screen->Rows; ++r) {
        Screen->RowMap[0][r] = Screen->RowMap[1][r] = (uint16_t)r;
        if (r >= PrimaryCopiedRows)
            Screen->PrimaryWrapped.Data[r] = 0;

        Screen->AltWrapped.Data[r] = 0;
    }
}

static void
ScreenInit(screen* Screen, uint32_t Cols, uint32_t Rows, uint32_t History, uint32_t* Palette)
{
    DASSERT(Cols && Cols <= MAX_COLS && Rows && Rows <= MAX_ROWS && History <= MAX_HISTORY_ROWS);
    alloc ScreenAlloc = Screen->ScreenAlloc;
    if (ScreenAlloc.Begin)
        FreeAlloc(&ScreenAlloc);
    else
        ScreenAlloc = AllocAlloc(MEMCHUNK_SIZE);

    memset(Screen, 0, sizeof(*Screen));
    Screen->ScreenAlloc = ScreenAlloc;
    Screen->ScrollbackHistory = (uint16_t)History;
    uint64_t PoolCells = MinU64((uint64_t)History * MAX_COLS,
                                (uint64_t)SCROLLBACK_POOL_BYTES / (sizeof(uint32_t) + sizeof(cell_style)));
    if (PoolCells) {
        Screen->Scrollback = CellsAlloc(&Screen->ScreenAlloc, PoolCells);
        Screen->ScrollbackWrapped =
            byteview{PUSH_ALLOC_UNINITIALIZED(&Screen->ScreenAlloc, uint8_t, History), History};
    } else {
        Screen->Scrollback = cells{};
        Screen->ScrollbackWrapped = byteview{};
    }

    Screen->Reply = PUSH_ALLOC(&Screen->ScreenAlloc, uint8_t, REPLY_CAPACITY);
    Screen->Osc = PUSH_ALLOC(&Screen->ScreenAlloc, uint8_t, OSC_CAPACITY);
    Screen->RowMap[0] = PUSH_ALLOC(&Screen->ScreenAlloc, uint16_t, MAX_ROWS);
    Screen->RowMap[1] = PUSH_ALLOC(&Screen->ScreenAlloc, uint16_t, MAX_ROWS);
    Screen->Tabs = PUSH_ALLOC(&Screen->ScreenAlloc, uint8_t, MAX_COLS);
    Screen->Cols = Cols;
    Screen->Rows = Rows;
    Screen->CurFg = CELL_DEFAULT_FG;
    Screen->CurBg = CELL_DEFAULT_BG;
    Screen->Palette = Palette;

    Screen->ScrollbackCap = MinU32(History, (uint32_t)(Screen->Scrollback.Size / Cols));

    ScreenAllocBuffers(Screen, 0);

    Screen->Cells = Screen->Primary;
    Screen->ActiveWrapped = Screen->PrimaryWrapped;
    Screen->Flags |= SCREEN_AUTO_WRAP;
    for (uint32_t Col = 0; Col < MAX_COLS; ++Col)
        Screen->Tabs[Col] = Col && Col % 8 == 0;
    Screen->Flags |= SCREEN_CURSOR_VISIBLE;
    Screen->CursorStyle = Cursor_BlinkingBlock;
    Screen->MouseMode = MouseMode_None;
    Screen->MouseFormat = MouseFormat_Default;

    for (uint32_t k = 0; k < 2; ++k) {
        Screen->SavedFg[k] = Screen->CurFg;
        Screen->SavedBg[k] = Screen->CurBg;
    }

    Screen->ScrollBot = Screen->Rows - 1;

    Screen->State = Parser_Ground;
    ScreenResetCsi(Screen);
}

static cells
ScreenResizeSrcCells(screen* Screen, uint32_t OldCols, uint32_t Idx)
{
    if (Idx < Screen->ScrollbackCount) {
        uint32_t Slot = ScreenHistorySlot(Screen, Idx);
        return CellsSlice(Screen->Scrollback, (uint64_t)Slot * OldCols, OldCols);
    }

    uint32_t Row = Idx - Screen->ScrollbackCount;

    return CellsSlice(Screen->Primary, (uint64_t)Screen->RowMap[0][Row] * OldCols, OldCols);
}

static uint8_t
ScreenResizeSrcWrap(screen* Screen, uint32_t Idx)
{
    if (Idx < Screen->ScrollbackCount) {
        uint32_t Slot = ScreenHistorySlot(Screen, Idx);
        return Screen->ScrollbackWrapped.Data[Slot];
    }

    return Screen->PrimaryWrapped.Data[Idx - Screen->ScrollbackCount];
}

static bool
CellIsBlankDefault(compact_cell Cell)
{
    compact_cell Blank = ScreenMakeCell(0x20, CELL_DEFAULT_FG, CELL_DEFAULT_BG, 0);
    return memcmp(&Cell, &Blank, sizeof(Blank)) == 0;
}

static cells
ScreenResizeBeginRow(cells EmitCells, byteview EmitWrap, uint32_t NewCols, uint64_t Slot, bool TailWrapped)
{
    compact_cell Blank = ScreenMakeCell(0x20, CELL_DEFAULT_FG, CELL_DEFAULT_BG, 0);
    cells Row = CellsSlice(EmitCells, Slot * NewCols, NewCols);
    for (uint32_t Col = 0; Col < NewCols; ++Col)
        CellsSet(Row, Col, Blank);

    EmitWrap.Data[Slot] = TailWrapped ? 1 : 0;
    return Row;
}

static void
ScreenResize(screen* Screen, alloc* Scratch, uint32_t NewCols, uint32_t NewRows)
{
    if (NewCols > 1024)
        NewCols = 1024;

    if (NewRows > 512)
        NewRows = 512;

    if (NewCols == 0)
        NewCols = 1;

    if (NewRows == 0)
        NewRows = 1;

    if (NewCols == Screen->Cols && NewRows == Screen->Rows)
        return;

    ++Screen->HistoryEpoch;
    uint32_t OldCols = Screen->Cols;
    uint32_t OldRows = Screen->Rows;
    uint32_t SrcTotal = Screen->ScrollbackCount + OldRows;
    uint16_t* PrimaryCursorCol = ((Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0) ? &Screen->SavedCursorCol[0] : &Screen->CursorCol;
    uint16_t* PrimaryCursorRow = ((Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0) ? &Screen->SavedCursorRow[0] : &Screen->CursorRow;
    uint32_t OldCursorCol = *PrimaryCursorCol;
    uint32_t CursorSrcRow = Screen->ScrollbackCount + *PrimaryCursorRow;

    uint32_t TrailingRows = 0;
    while (SrcTotal > CursorSrcRow + 1 && !ScreenResizeSrcWrap(Screen, SrcTotal - 1)) {
        cells Row = ScreenResizeSrcCells(Screen, OldCols, SrcTotal - 1);
        uint32_t Col = 0;
        while (Col < OldCols && CellIsBlankDefault(CellsGet(Row, Col)))
            ++Col;
        if (Col != OldCols)
            break;

        --SrcTotal;
        ++TrailingRows;
    }

    uint32_t NewScrollbackCap =
        MinU32((uint32_t)Screen->ScrollbackHistory, (uint32_t)(Screen->Scrollback.Size / NewCols));
    uint64_t MaxEmitted = NewScrollbackCap + NewRows;

    DASSERT(Scratch->Begin);
    uint8_t* ScratchAt = Scratch->At;
    cells EmitCells = CellsAlloc(Scratch, MaxEmitted * NewCols);
    byteview EmitWrap{PUSH_ALLOC_UNINITIALIZED(Scratch, uint8_t, MaxEmitted), MaxEmitted};

    uint32_t EmitCount = 0;
    uint32_t PrimaryEmitRow = 0xFFFFFFFFu;
    uint32_t CursorEmitRow = 0xFFFFFFFFu;
    uint32_t CursorEmitCol = 0;

    uint32_t i = 0;
    if (NewCols == OldCols) {
        for (uint32_t Row = 0; Row < SrcTotal; ++Row) {
            uint32_t Slot = EmitCount++ % MaxEmitted;
            CellsCopy(CellsSlice(EmitCells, (uint64_t)Slot * NewCols, NewCols), ScreenResizeSrcCells(Screen, OldCols, Row));
            EmitWrap.Data[Slot] = ScreenResizeSrcWrap(Screen, Row);
        }

        PrimaryEmitRow = Screen->ScrollbackCount;
        CursorEmitRow = CursorSrcRow;
        CursorEmitCol = OldCursorCol;
        if (OldCursorCol == OldCols && ScreenResizeSrcWrap(Screen, CursorSrcRow) && CursorSrcRow + 1 < SrcTotal) {
            CursorEmitRow = CursorSrcRow + 1;
            CursorEmitCol = 0;
        }

        i = SrcTotal;
    }

    while (i < SrcTotal) {
        uint32_t Start = i;

        while (i < SrcTotal && ScreenResizeSrcWrap(Screen, i) && i + 1 < SrcTotal)
            ++i;
        uint32_t End = i;
        ++i;

        uint32_t SrcCount = End - Start + 1;
        bool TailWrapped = ScreenResizeSrcWrap(Screen, End) != 0;
        bool PrimaryStart = Start <= Screen->ScrollbackCount && End >= Screen->ScrollbackCount;

        uint32_t Length = (SrcCount - 1) * OldCols;
        if (TailWrapped) {
            Length += OldCols;
        } else {
            cells LastRow = ScreenResizeSrcCells(Screen, OldCols, End);
            uint32_t LastUsed = OldCols;
            while (LastUsed > 0 && CellIsBlankDefault(CellsGet(LastRow, LastUsed - 1)))
                --LastUsed;
            Length += LastUsed;
        }

        uint32_t LineCursorLogicalCol = 0xFFFFFFFFu;
        if (CursorSrcRow >= Start && CursorSrcRow <= End) {
            LineCursorLogicalCol = (CursorSrcRow - Start) * OldCols + OldCursorCol;
        }

        uint32_t EmitRows = 1;
        uint32_t DstCol = 0;
        cells DstRow = ScreenResizeBeginRow(EmitCells, EmitWrap, NewCols, (EmitCount + EmitRows - 1) % MaxEmitted, TailWrapped);

        for (uint32_t Source = 0; Source < Length; ++Source) {
            compact_cell Cell = CellsGet(ScreenResizeSrcCells(Screen, OldCols, Start + Source / OldCols), Source % OldCols);
            uint32_t Attrs = CellFlags(Cell) & CELL_FLAG_MASK;
            if (Attrs & (Attr_Continuation | Attr_WrapPadding))
                continue;

            uint32_t Width = MinU32(NewCols, Attrs & Attr_Wide ? 2u : MaxU32(1u, CodepointWidth(Cell.Codepoint)));
            if (DstCol + Width > NewCols) {
                if (DstCol < NewCols)
                    CellsSet(DstRow, DstCol, ScreenMakeCell(0x20, CELL_DEFAULT_FG, CELL_DEFAULT_BG, Attr_WrapPadding));

                EmitWrap.Data[(EmitCount + EmitRows - 1) % MaxEmitted] = 1;
                ++EmitRows;
                DstCol = 0;
                DstRow = ScreenResizeBeginRow(EmitCells, EmitWrap, NewCols, (EmitCount + EmitRows - 1) % MaxEmitted, TailWrapped);
            }

            if (LineCursorLogicalCol == Source ||
                ((Attrs & Attr_Wide) && LineCursorLogicalCol == Source + 1)) {
                CursorEmitRow = EmitCount + EmitRows - 1;
                CursorEmitCol = DstCol + (LineCursorLogicalCol == Source ? 0 : Width - 1);
            }

            if (PrimaryStart && PrimaryEmitRow == 0xFFFFFFFFu && Source / OldCols >= Screen->ScrollbackCount - Start)
                PrimaryEmitRow = EmitCount + EmitRows - 1;

            Attrs &= ~(Attr_Wide | Attr_Continuation);
            if (Width == 2)
                Attrs |= Attr_Wide;

            ScreenSetFlags(&Cell, Attrs);
            CellsSet(DstRow, DstCol++, Cell);

            if (Width == 2) {
                Cell.Codepoint = 0;
                ScreenSetFlags(&Cell, (Attrs & ~Attr_Wide) | Attr_Continuation);
                CellsSet(DstRow, DstCol++, Cell);
            }
        }

        if (LineCursorLogicalCol != 0xFFFFFFFFu && LineCursorLogicalCol >= Length) {
            CursorEmitRow = EmitCount + EmitRows - 1;
            CursorEmitCol = MinU32(NewCols, DstCol + LineCursorLogicalCol - Length);
            if (CursorEmitCol == NewCols && OldCursorCol != OldCols)
                CursorEmitCol = NewCols - 1;
        }

        if (PrimaryStart && PrimaryEmitRow == 0xFFFFFFFFu)
            PrimaryEmitRow = EmitCount + EmitRows - 1;

        EmitCount += EmitRows;
    }

    if (TrailingRows) {
        DASSERT(PrimaryEmitRow != 0xFFFFFFFFu);
        uint32_t Available = PrimaryEmitRow + NewRows > EmitCount ? PrimaryEmitRow + NewRows - EmitCount : 0;
        TrailingRows = MinU32(TrailingRows, Available);
        for (uint32_t Row = 0; Row < TrailingRows; ++Row)
            ScreenResizeBeginRow(EmitCells, EmitWrap, NewCols, EmitCount++ % MaxEmitted, false);
    }

    uint32_t PrimaryFillCount;
    uint32_t NewPrimaryEmitStart;
    uint32_t NewScrollbackCount;
    uint32_t ScrollbackEmitStart;

    if (EmitCount <= NewRows) {
        PrimaryFillCount = EmitCount;
        NewPrimaryEmitStart = 0;
        NewScrollbackCount = 0;
        ScrollbackEmitStart = 0;
    } else {
        PrimaryFillCount = NewRows;
        NewPrimaryEmitStart = EmitCount - NewRows;
        uint32_t FullScrollback = NewPrimaryEmitStart;
        if (FullScrollback > NewScrollbackCap) {
            ScrollbackEmitStart = FullScrollback - NewScrollbackCap;
            NewScrollbackCount = NewScrollbackCap;
        } else {
            ScrollbackEmitStart = 0;
            NewScrollbackCount = FullScrollback;
        }
    }

    Screen->Cols = NewCols;
    Screen->Rows = NewRows;
    Screen->ScrollbackCap = NewScrollbackCap;
    Screen->ScrollbackHead = (NewScrollbackCap > 0 && NewScrollbackCount < NewScrollbackCap) ? NewScrollbackCount : 0;
    Screen->ScrollbackCount = NewScrollbackCount;
    Screen->HistorySequence = MaxU64(Screen->HistorySequence, (uint64_t)NewScrollbackCount);

    Screen->ScreenAlloc.At = Screen->Tabs + MAX_COLS;
    ScreenAllocBuffers(Screen, PrimaryFillCount);

    for (uint32_t r = 0; r < PrimaryFillCount; ++r) {
        CellsCopy(CellsSlice(Screen->Primary, (uint64_t)r * NewCols, NewCols),
                          CellsSlice(EmitCells, (uint64_t)((NewPrimaryEmitStart + r) % MaxEmitted) * NewCols, NewCols));
        Screen->PrimaryWrapped.Data[r] = EmitWrap.Data[(NewPrimaryEmitStart + r) % MaxEmitted];
    }

    for (uint32_t r = 0; r < NewScrollbackCount; ++r) {
        CellsCopy(CellsSlice(Screen->Scrollback, (uint64_t)r * NewCols, NewCols),
                          CellsSlice(EmitCells, (uint64_t)((ScrollbackEmitStart + r) % MaxEmitted) * NewCols, NewCols));
        Screen->ScrollbackWrapped.Data[r] = EmitWrap.Data[(ScrollbackEmitStart + r) % MaxEmitted];
    }

    Screen->Cells = ((Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0) ? Screen->Alt : Screen->Primary;
    Screen->ActiveWrapped = ((Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0) ? Screen->AltWrapped : Screen->PrimaryWrapped;

    if (CursorEmitRow != 0xFFFFFFFFu) {
        if (CursorEmitRow >= NewPrimaryEmitStart && CursorEmitRow < NewPrimaryEmitStart + PrimaryFillCount) {
            *PrimaryCursorRow = CursorEmitRow - NewPrimaryEmitStart;
            *PrimaryCursorCol = CursorEmitCol;
        } else {
            *PrimaryCursorRow = PrimaryFillCount > 0 ? PrimaryFillCount - 1 : 0;
            *PrimaryCursorCol = 0;
        }
    }

    if (((Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0) || CursorEmitRow == 0xFFFFFFFFu) {
        if (Screen->CursorRow >= Screen->Rows)
            Screen->CursorRow = Screen->Rows - 1;

        if (Screen->CursorCol >= Screen->Cols)
            Screen->CursorCol = Screen->Cols - 1;
    }

    for (uint32_t k = ((Screen->Flags & SCREEN_IN_ALT_SCREEN) != 0) ? 1 : 0; k < 2; ++k) {
        if (Screen->SavedCursorRow[k] >= Screen->Rows)
            Screen->SavedCursorRow[k] = Screen->Rows - 1;

        if (Screen->SavedCursorCol[k] >= Screen->Cols)
            Screen->SavedCursorCol[k] = Screen->Cols - 1;
    }

    Screen->ScrollTop = 0;
    Screen->ScrollBot = Screen->Rows - 1;

    Scratch->At = ScratchAt;
}

static uint32_t
ScreenAsciiSize(byteview Bytes)
{
    uint32_t Size = 0;
    while (Bytes.Size - Size >= sizeof(uint64_t)) {
        uint64_t Word;
        memcpy(&Word, Bytes.Data + Size, sizeof(Word));
        if (((Word + 0x0101010101010101ull) | (Word - 0x2020202020202020ull) | Word) & 0x8080808080808080ull)
            break;

        Size += sizeof(Word);
    }
    while (Size < Bytes.Size && Bytes.Data[Size] >= 0x20 && Bytes.Data[Size] < 0x7f)
        ++Size;
    return Size;
}

static void
ScreenWriteAscii(cells Dest, uint8_t* Bytes, uint32_t Size, compact_cell Cell)
{
    for (uint32_t At = 0; At < Size; ++At) {
        Cell.Codepoint = Bytes[At];
        CellsSet(Dest, At, Cell);
    }
}

static void
ScreenFeed(screen* Screen, byteview Bytes)
{
    for (uint64_t i = 0; i < Bytes.Size; ++i) {
        uint8_t Byte = Bytes.Data[i];
        if (Screen->State == Parser_Ground && !Screen->Utf8Need && !Screen->Charsets[Screen->ActiveCharset] &&
            Screen->CursorCol < Screen->Cols && Byte >= 0x20 && Byte < 0x7f) {
            uint32_t Size = ScreenAsciiSize(
                byteview{Bytes.Data + i, MinU64(Bytes.Size - i, (uint64_t)(Screen->Cols - Screen->CursorCol))});

            if (Screen->Flags & SCREEN_INSERT_MODE)
                ScreenInsertChars(Screen, Size);

            cells Row = ScreenRow(Screen, Screen->CursorRow);
            ScreenEraseWideEdges(Screen, Row, Size);
            compact_cell Cell = ScreenCurrent(Screen, 0, 0);
            ScreenWriteAscii(CellsSlice(Row, Screen->CursorCol, Size), Bytes.Data + i, Size, Cell);
            Screen->CursorCol += Size;
            i += Size - 1;
            continue;
        }

        if (Byte == 0x18 || Byte == 0x1a) {
            Screen->State = Parser_Ground;
            Screen->Utf8Need = 0;
            Screen->OscSize = 0;
            continue;
        }

        if (Screen->State == Parser_OscEsc && Byte != '\\') {
            Screen->OscSize = 0;
            Screen->Flags &= ~(SCREEN_OSC_OVERFLOW);
            Screen->State = Parser_Esc;
        }

        if (Byte == 27 && Screen->State != Parser_Osc && Screen->State != Parser_OscEsc &&
            Screen->State != Parser_Dcs && Screen->State != Parser_DcsEsc) {
            Screen->State = Parser_Esc;
            Screen->Utf8Need = 0;
            continue;
        }

        switch (Screen->State) {
        case Parser_Ground: {
            ScreenStepGround(Screen, Byte);
        } break;

        case Parser_Esc: {
            if (Byte >= 0x7f)
                break;

            if (Byte < 0x20) {
                ScreenHandleControl(Screen, Byte);
                break;
            }

            if (Byte == '[') {
                ScreenResetCsi(Screen);
                Screen->State = Parser_Csi;
            } else if (Byte == 'D' || Byte == 'E') {
                Screen->CursorCol = Byte == 'E' ? 0 : MinI32(Screen->CursorCol, Screen->Cols - 1);
                ScreenNewline(Screen);
                Screen->State = Parser_Ground;
            } else if (Byte == 'H') {
                Screen->Tabs[MinI32(Screen->CursorCol, Screen->Cols - 1)] = 1;
                Screen->State = Parser_Ground;
            } else if (Byte == 'M') {
                Screen->CursorCol = MinI32(Screen->CursorCol, Screen->Cols - 1);
                if (Screen->CursorRow == Screen->ScrollTop)
                    ScreenScrollDown(Screen);
                else if (Screen->CursorRow > 0)
                    --Screen->CursorRow;

                Screen->State = Parser_Ground;
            } else if (Byte == '7') {
                ScreenSaveCursor(Screen);
                Screen->State = Parser_Ground;
            } else if (Byte == '8') {
                ScreenRestoreCursor(Screen);
                Screen->State = Parser_Ground;
            } else if (Byte == 'c') {
                if (Screen->Flags & SCREEN_IN_ALT_SCREEN)
                    ScreenLeaveAltScreen(Screen);

                Screen->CursorCol = 0;
                Screen->CursorRow = 0;
                Screen->CurFg = CELL_DEFAULT_FG;
                Screen->CurBg = CELL_DEFAULT_BG;
                Screen->ScrollTop = 0;
                Screen->ScrollBot = Screen->Rows - 1;
                Screen->Flags &= ~(SCREEN_ORIGIN_MODE);
                for (uint32_t Col = 0; Col < MAX_COLS; ++Col)
                    Screen->Tabs[Col] = Col && Col % 8 == 0;
                Screen->Flags &= ~(SCREEN_APPLICATION_CURSOR_KEYS);
                Screen->Flags |= SCREEN_AUTO_WRAP;
                Screen->Flags &= ~(SCREEN_INSERT_MODE);
                Screen->Flags &= ~(SCREEN_BRACKETED_PASTE);
                Screen->Flags &= ~(SCREEN_FOCUS_REPORTING);
                Screen->Flags &= ~(SCREEN_WIN32_INPUT);
                Screen->CurAttrs = 0;
                memset(Screen->Charsets, 0, sizeof(Screen->Charsets));
                Screen->ActiveCharset = 0;
                Screen->Flags |= SCREEN_CURSOR_VISIBLE;
                Screen->CursorStyle = Cursor_BlinkingBlock;
                Screen->MouseMode = MouseMode_None;
                Screen->MouseFormat = MouseFormat_Default;
                for (uint32_t Slot = 0; Slot < 2; ++Slot) {
                    Screen->SavedCursorCol[Slot] = 0;
                    Screen->SavedCursorRow[Slot] = 0;
                    Screen->SavedFg[Slot] = CELL_DEFAULT_FG;
                    Screen->SavedBg[Slot] = CELL_DEFAULT_BG;
                    Screen->SavedAttrs[Slot] = 0;
                    Screen->Flags &= ~(SCREEN_SAVED_ORIGIN << (Slot));
                    memset(Screen->SavedCharsets[Slot], 0, sizeof(Screen->SavedCharsets[Slot]));
                    Screen->SavedActiveCharset[Slot] = 0;
                }
                ScreenEraseRange(Screen, 0, Screen->Cols * Screen->Rows);

                for (uint32_t r = 0; r < Screen->Rows; ++r)
                    Screen->ActiveWrapped.Data[r] = 0;
                Screen->State = Parser_Ground;
            } else if (Byte == '(' || Byte == ')' || Byte == '*' || Byte == '+') {
                Screen->CharsetTarget = Byte == '(' ? 0 : Byte == ')' ? 1 : Byte == '*' ? 2 : 3;
                Screen->State = Parser_EscCharset;
            } else if (Byte == '=' || Byte == '>') {
                Screen->State = Parser_Ground;
            } else if (Byte == ']') {
                Screen->OscSize = 0;
                Screen->Flags &= ~(SCREEN_OSC_OVERFLOW);
                Screen->State = Parser_Osc;
            } else if (Byte == 'P' || Byte == '_' || Byte == '^' || Byte == 'X') {
                Screen->State = Parser_Dcs;
            } else {
                Screen->State = Parser_Ground;
            }
        } break;

        case Parser_EscCharset: {
            if (Byte >= 0x7f)
                break;

            if (Byte < 0x20) {
                ScreenHandleControl(Screen, Byte);
                break;
            }

            Screen->Charsets[Screen->CharsetTarget] = Byte == '0';
            Screen->State = Parser_Ground;
        } break;

        case Parser_Osc: {
            if (Byte == 0x07) {
                ScreenDispatchOsc(Screen, true);
                Screen->State = Parser_Ground;
            } else if (Byte == 0x1B) {
                Screen->State = Parser_OscEsc;
            } else {
                if (Screen->OscSize < OSC_CAPACITY)
                    Screen->Osc[Screen->OscSize++] = Byte;
                else
                    Screen->Flags |= SCREEN_OSC_OVERFLOW;
            }
        } break;

        case Parser_OscEsc: {
            if (Byte == '\\') {
                ScreenDispatchOsc(Screen, false);
                Screen->State = Parser_Ground;
            } else {
                Screen->OscSize = 0;
                Screen->Flags &= ~(SCREEN_OSC_OVERFLOW);
                Screen->State = Parser_Osc;
            }
        } break;

        case Parser_Dcs: {
            if (Byte == 0x1B)
                Screen->State = Parser_DcsEsc;
        } break;

        case Parser_DcsEsc: {
            if (Byte == '\\')
                Screen->State = Parser_Ground;
            else
                Screen->State = Parser_Dcs;
        } break;

        case Parser_Csi: {
            if (Byte < 0x20) {
                ScreenHandleControl(Screen, Byte);
            } else if (Byte >= '<' && Byte <= '?') {
                if (!Screen->CsiPrefix && !Screen->CsiIntermediate && !Screen->ParamCount && !(Screen->Flags & SCREEN_PARAM_HAS_DIGITS))
                    Screen->CsiPrefix = Byte;
                else
                    Screen->CsiIntermediate = 0xff;
            } else if (Byte >= '0' && Byte <= ';' && Screen->CsiIntermediate) {
                Screen->CsiIntermediate = 0xff;
            } else if (Byte >= '0' && Byte <= '9') {
                if (!(Screen->Flags & SCREEN_PARAM_HAS_DIGITS)) {
                    if (Screen->ParamCount < MAX_CSI_PARAMS)
                        Screen->Params[Screen->ParamCount] = 0;

                    Screen->Flags |= SCREEN_PARAM_HAS_DIGITS;
                }

                if (Screen->ParamCount < MAX_CSI_PARAMS)
                    Screen->Params[Screen->ParamCount] =
                        MinU32(Screen->Params[Screen->ParamCount], 100000u) * 10 + (Byte - '0');
            } else if (Byte == ';' || Byte == ':') {
                Screen->ParamCount = MinU32(Screen->ParamCount + 1u, MAX_CSI_PARAMS);
                Screen->Flags &= ~(SCREEN_PARAM_HAS_DIGITS);
                if (Screen->ParamCount < MAX_CSI_PARAMS) {
                    Screen->Params[Screen->ParamCount] = 0xFFFFFFFFu;
                    SET_FLAG(Screen->Flags, SCREEN_SUBPARAM << (Screen->ParamCount), Byte == ':');
                }
            } else if (Byte >= 0x20 && Byte <= 0x2F) {
                Screen->CsiIntermediate = Screen->CsiIntermediate ? 0xff : Byte;
            } else if (Byte >= 0x40 && Byte <= 0x7E) {
                if (((Screen->Flags & SCREEN_PARAM_HAS_DIGITS) != 0) || Screen->ParamCount)
                    Screen->ParamCount = MinU32(Screen->ParamCount + 1u, MAX_CSI_PARAMS);

                if (Byte != 'm' || Screen->CsiPrefix) {
                    for (uint32_t Param = 0; Param < Screen->ParamCount; ++Param) {
                        if (((Screen->Flags & (SCREEN_SUBPARAM << (Param))) != 0))
                            Screen->CsiIntermediate = 0xff;
                    }
                }

                if (Screen->CsiPrefix) {
                    if (Screen->CsiPrefix == '?' && !Screen->CsiIntermediate && (Byte == 'h' || Byte == 'l'))
                        ScreenDispatchPrivateMode(Screen, Byte == 'h');
                } else {
                    ScreenDispatchCsi(Screen, Byte);
                }

                Screen->State = Parser_Ground;
            }
        } break;
        }
    }
}
