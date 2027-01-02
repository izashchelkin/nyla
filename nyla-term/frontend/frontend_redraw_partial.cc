#define REDRAW_HISTORY 8
#define REDRAW_ROWS (MAX_ROWS + 2)
#define REDRAW_WORDS ((REDRAW_ROWS + 63) / 64)
#define REDRAW_MAX_REGIONS 8
#define REDRAW_BOX_MARGIN 4.0f

struct redraw_row
{
    uint64_t Hash;
    uint32_t BgBegin;
    uint32_t BgEnd;
    uint32_t GlyphBegin;
    uint32_t GlyphEnd;
    uint8_t  Up;
    uint8_t  Down;
};

struct redraw_region
{
    uint32_t First;
    uint32_t Last;
};

struct redraw_box
{
    uint32_t X0;
    uint32_t Y0;
    uint32_t X1;
    uint32_t Y1;
};

struct redraw_area
{
    rhi_rect Rect;
    uint32_t First;
    uint32_t Last;
};

struct frontend_redraw
{
    redraw_row            Rows[REDRAW_ROWS];
    uint64_t              Changed[REDRAW_WORDS];
    uint64_t              History[REDRAW_HISTORY][REDRAW_WORDS];
    redraw_box            HistoryBox[REDRAW_HISTORY];
    uint64_t              HistoryFrame[REDRAW_HISTORY];
    uint64_t              Frame;
    uint64_t              OutputFrame;
    uint64_t              RulesHash;
    draw                  Draw;
    scrollbar_draw        ScrollbarDraw;
    float3                Clear;
    rhi_graphics_pipeline Pipeline;
    cell_instance         Cursor;
    cell_instance         Bar[SEARCH_OVERVIEW_BINS * 2 + 4];
    uint32_t              BarCount;
    uint32_t              RowCount;
    uint32_t              ExtraBgBegin;
    uint32_t              ExtraBgEnd;
    uint32_t              RulesBegin;
    uint32_t              Redrawn;
    uint32_t              Coverage;
    uint32_t              Up;
    uint32_t              Down;
    bool                  CursorDrawn;
    bool                  Full;
};

static void
RedrawInit(frontend* App, rhi_init_desc* Config)
{
    App->Renderer.Redraw = PUSH_ALLOC(&PermanentAlloc, frontend_redraw, 1);
    App->Renderer.Redraw->Full = true;
    Config->PreserveOutput = true;
}

static uint64_t
RedrawMix(uint64_t Hash, uint64_t Value)
{
    Hash = (Hash ^ Value) * 0x9e3779b97f4a7c15ull;
    return Hash ^ (Hash >> 31);
}

static uint64_t
RedrawInstance(uint64_t Hash, cell_instance* I)
{
    return RedrawMix(RedrawMix(Hash, I->Cell | ((uint64_t)I->Glyph << 32)), I->Color);
}

static void
RedrawMark(frontend_redraw* R, uint32_t First, uint32_t Last)
{
    Last = MinU32(Last, (uint32_t)REDRAW_ROWS - 1);
    for (uint32_t Row = First; Row <= Last; ++Row)
        R->Changed[Row / 64] |= 1ull << (Row % 64);
}

static void
RedrawRow(frontend* App, cell_instance* Instances, uint32_t Row, uint32_t BgBegin, uint32_t BgEnd, uint32_t GlyphBegin,
          uint32_t GlyphEnd)
{
    frontend_redraw* R = App->Renderer.Redraw;
    text_font* Font = App->Renderer.Font;
    DASSERT(Row < REDRAW_ROWS);

    if (!Row) {
        R->Up = 0;
        R->Down = 0;
    }

    float CellHeight = (float)Font->CellHeight;
    uint64_t Hash = 1;
    uint32_t Up = 0;
    uint32_t Down = 0;
    for (uint32_t i = BgBegin; i < BgEnd; ++i)
        Hash = RedrawInstance(Hash, Instances + i);

    for (uint32_t i = GlyphBegin; i < GlyphEnd; ++i) {
        cell_instance* I = Instances + i;
        Hash = RedrawInstance(Hash, I);
        if (((I->Glyph >> 12) & 15) != CellKind_Glyph)
            continue;

        font_glyph* Glyph = Font->Glyphs + (I->Glyph & 4095);
        Hash = RedrawMix(Hash, Glyph->Index | ((uint64_t)Glyph->Style << 32));

        float Top = Glyph->Rect.y;
        float Bottom = Top + Glyph->Rect.w;
        if (Top < 0)
            Up = MaxU32(Up, (uint32_t)ceilf(-Top / CellHeight));

        if (Bottom > CellHeight)
            Down = MaxU32(Down, (uint32_t)ceilf((Bottom - CellHeight) / CellHeight));
    }

    Up = MinU32(Up, 255u);
    Down = MinU32(Down, 255u);

    redraw_row* Old = R->Rows + Row;
    if (Old->Hash != Hash) {
        uint32_t Above = MaxU32(Up, (uint32_t)Old->Up);
        uint32_t Below = MaxU32(Down, (uint32_t)Old->Down);
        RedrawMark(R, Row > Above ? Row - Above : 0, Row + Below);
    }

    *Old = redraw_row{Hash, BgBegin, BgEnd, GlyphBegin, GlyphEnd, (uint8_t)Up, (uint8_t)Down};
    R->Up = MaxU32(R->Up, Up);
    R->Down = MaxU32(R->Down, Down);
    R->RowCount = Row + 1;
}

static void
RedrawRules(frontend* App, cell_instance* Instances, uint32_t BgBegin, uint32_t BgEnd, uint32_t Begin, uint32_t End)
{
    frontend_redraw* R = App->Renderer.Redraw;
    uint64_t Hash = 1;
    for (uint32_t i = BgBegin; i < BgEnd; ++i)
        Hash = RedrawInstance(Hash, Instances + i);

    for (uint32_t i = Begin; i < End; ++i)
        Hash = RedrawInstance(Hash, Instances + i);

    if (Hash != R->RulesHash)
        R->Full = true;

    R->RulesHash = Hash;
    R->ExtraBgBegin = BgBegin;
    R->ExtraBgEnd = BgEnd;
    R->RulesBegin = Begin;
}

static uint32_t
RedrawRowCount(frontend* App)
{
    return App->Renderer.Redraw->Redrawn;
}

static uint32_t
RedrawCoverage(frontend* App)
{
    return App->Renderer.Redraw->Coverage;
}

static void
RedrawCursor(frontend_redraw* R, cell_instance* Cursor)
{
    uint32_t Row = (Cursor->Cell >> 10) & 1023;
    RedrawMark(R, Row, Row);
}

static bool
RedrawEmpty(redraw_box Box)
{
    return Box.X0 >= Box.X1 || Box.Y0 >= Box.Y1;
}

static redraw_box
RedrawUnion(redraw_box A, redraw_box B)
{
    if (RedrawEmpty(A))
        return B;

    if (RedrawEmpty(B))
        return A;

    return redraw_box{MinU32(A.X0, B.X0), MinU32(A.Y0, B.Y0), MaxU32(A.X1, B.X1), MaxU32(A.Y1, B.Y1)};
}

static redraw_box
RedrawBox(redraw_frame* F, float X, float Y, float Width, float Height)
{
    float Right = (float)F->Width;
    float Bottom = (float)F->Height;
    return redraw_box{(uint32_t)ClampF32(floorf(X - REDRAW_BOX_MARGIN), 0.0f, Right),
                      (uint32_t)ClampF32(floorf(Y - REDRAW_BOX_MARGIN), 0.0f, Bottom),
                      (uint32_t)ClampF32(ceilf(X + Width + REDRAW_BOX_MARGIN), 0.0f, Right),
                      (uint32_t)ClampF32(ceilf(Y + Height + REDRAW_BOX_MARGIN), 0.0f, Bottom)};
}

static redraw_box
RedrawScrollbarBox(redraw_frame* F, scrollbar_draw* D)
{
    float Width = MaxF32(D->Size.x, D->MarkerWidth);
    return RedrawBox(F, D->Origin.x + (D->Size.x - Width) * 0.5f, D->Origin.y, Width, D->Size.y);
}

static uint32_t
RedrawRowAt(redraw_frame* F, uint32_t Visible, uint32_t Y)
{
    uint32_t CellHeight = (uint32_t)F->Draw.Cells.CellSize.y;
    uint32_t Padding = (uint32_t)F->Draw.Cells.Origin.y;
    uint32_t Row = Y > Padding ? (Y - Padding) / CellHeight : 0;
    return MinU32(Row, Visible - 1);
}

static void
RedrawPass(frontend* App, rhi_cmdlist Cmd, redraw_frame* F)
{
    frontend_renderer* Renderer = &App->Renderer;
    frontend_redraw* R = Renderer->Redraw;
    uint64_t Frame = ++R->Frame;
    uint32_t Visible = App->Screen.Rows + 1;

    bool Full = R->Full || F->Invalid || F->Draw.ScrollOffset != 0.0f || Visible > R->RowCount ||
                R->Pipeline != Renderer->Pipeline || memcmp(&F->Draw, &R->Draw, sizeof(draw)) ||
                memcmp(&F->Clear, &R->Clear, sizeof(float3));

    if (F->CursorDrawn != R->CursorDrawn || memcmp(&F->Cursor, &R->Cursor, sizeof(cell_instance))) {
        if (R->CursorDrawn)
            RedrawCursor(R, &R->Cursor);

        if (F->CursorDrawn)
            RedrawCursor(R, &F->Cursor);
    }

    redraw_box Box{};
    if (F->BarCount != R->BarCount || memcmp(F->Bar, R->Bar, F->BarCount * sizeof(cell_instance)) ||
        memcmp(&F->ScrollbarDraw, &R->ScrollbarDraw, sizeof(scrollbar_draw)))
        Box = RedrawUnion(RedrawScrollbarBox(F, &R->ScrollbarDraw), RedrawScrollbarBox(F, &F->ScrollbarDraw));

    R->Draw = F->Draw;
    R->ScrollbarDraw = F->ScrollbarDraw;
    R->Clear = F->Clear;
    R->Pipeline = Renderer->Pipeline;
    R->Cursor = F->Cursor;
    R->CursorDrawn = F->CursorDrawn;
    R->BarCount = F->BarCount;
    memcpy(R->Bar, F->Bar, F->BarCount * sizeof(cell_instance));
    R->Full = false;

    uint32_t Slot = Frame % REDRAW_HISTORY;
    if (Full)
        memset(R->History[Slot], 0xff, sizeof(R->Changed));
    else
        memcpy(R->History[Slot], R->Changed, sizeof(R->Changed));

    R->HistoryBox[Slot] = Box;
    R->HistoryFrame[Slot] = Frame;
    memset(R->Changed, 0, sizeof(R->Changed));

    bool Own = F->Color == Renderer->Output.Color;
    uint64_t Age = Own ? (R->OutputFrame ? Frame - R->OutputFrame : 0) : RhiGetOutputAge();
    if (Own)
        R->OutputFrame = Frame;

    uint64_t Mask[REDRAW_WORDS]{};
    redraw_box Dirty{};
    Full = Full || !Age || Age > REDRAW_HISTORY;
    for (uint64_t i = 0; !Full && i < Age; ++i) {
        uint64_t At = Frame - i;
        Full = R->HistoryFrame[At % REDRAW_HISTORY] != At;
        for (uint32_t Word = 0; Word < REDRAW_WORDS; ++Word)
            Mask[Word] |= R->History[At % REDRAW_HISTORY][Word];

        Dirty = RedrawUnion(Dirty, R->HistoryBox[At % REDRAW_HISTORY]);
    }

    RhiSetClearColor(F->Clear.x, F->Clear.y, F->Clear.z);
    if (Full) {
        RhiPassBegin("Terminal", &F->Color, 1, nullptr, Pass_ClearColor);
        DrawFrame(App, Cmd, F);
        RhiPassEnd();
        RhiSetPresentRects(nullptr, 0);
        R->Redrawn = Visible;
        R->Coverage = 100;
        return;
    }

    redraw_region Regions[REDRAW_ROWS / 2 + 1];
    uint32_t RegionCount = 0;
    for (uint32_t Row = 0; Row < Visible; ++Row) {
        if (!((Mask[Row / 64] >> (Row % 64)) & 1))
            continue;

        if (RegionCount && Regions[RegionCount - 1].Last + 1 == Row)
            Regions[RegionCount - 1].Last = Row;
        else
            Regions[RegionCount++] = redraw_region{Row, Row};
    }

    while (RegionCount > REDRAW_MAX_REGIONS) {
        uint32_t Merge = 0;
        for (uint32_t i = 1; i + 1 < RegionCount; ++i) {
            if (Regions[i + 1].First - Regions[i].Last < Regions[Merge + 1].First - Regions[Merge].Last)
                Merge = i;
        }

        Regions[Merge].Last = Regions[Merge + 1].Last;
        memmove(Regions + Merge + 1, Regions + Merge + 2, (RegionCount - Merge - 2) * sizeof(redraw_region));
        --RegionCount;
    }

    uint32_t CellHeight = (uint32_t)F->Draw.Cells.CellSize.y;
    uint32_t Padding = (uint32_t)F->Draw.Cells.Origin.y;
    redraw_area Areas[REDRAW_MAX_REGIONS + 1];
    uint32_t AreaCount = 0;
    R->Redrawn = 0;
    for (uint32_t i = 0; i < RegionCount; ++i) {
        redraw_region* Region = Regions + i;
        uint32_t Top = Region->First ? Padding + Region->First * CellHeight : 0;
        uint32_t Bottom = Region->Last + 1 == Visible ? F->Height : Padding + (Region->Last + 1) * CellHeight;
        Bottom = MinU32(Bottom, F->Height);
        if (Top >= Bottom)
            continue;

        Areas[AreaCount++] = redraw_area{rhi_rect{0, Top, F->Width, Bottom - Top}, Region->First, Region->Last};
        R->Redrawn += Region->Last - Region->First + 1;
    }

    if (!RedrawEmpty(Dirty)) {
        Areas[AreaCount++] =
            redraw_area{rhi_rect{Dirty.X0, Dirty.Y0, Dirty.X1 - Dirty.X0, Dirty.Y1 - Dirty.Y0},
                        RedrawRowAt(F, Visible, Dirty.Y0), RedrawRowAt(F, Visible, Dirty.Y1 - 1)};
    }

    rhi_rect Rects[REDRAW_MAX_REGIONS + 1];
    R->Coverage = 0;
    if (!AreaCount) {
        Rects[0] = rhi_rect{0, 0, 1, 1};
        RhiSetPresentRects(Rects, 1);
        return;
    }

    uint64_t Painted = 0;
    RhiPassBegin("Terminal", &F->Color, 1, nullptr, (rhi_pass_flags)0);
    for (uint32_t i = 0; i < AreaCount; ++i) {
        redraw_area* Area = Areas + i;
        rhi_rect* Rect = &Area->Rect;
        RhiCmdSetScissor(Cmd, Rect);
        RhiCmdClearRect(Cmd, Rect);

        uint32_t First = Area->First > R->Down ? Area->First - R->Down : 0;
        uint32_t Last = MinU32(Area->Last + R->Up, R->RowCount - 1);
        DrawInstances(App, Cmd, F, R->ExtraBgBegin, R->ExtraBgEnd);
        DrawInstances(App, Cmd, F, R->Rows[Last].BgBegin, R->Rows[First].BgEnd);
        DrawInstances(App, Cmd, F, R->Rows[First].GlyphBegin, R->Rows[Last].GlyphEnd);
        DrawInstances(App, Cmd, F, R->RulesBegin, F->ScrollbarFirst);
        DrawScrollbar(App, Cmd, F);

        Rects[i] = *Rect;
        Painted += (uint64_t)Rect->Width * Rect->Height;
    }

    RhiPassEnd();
    RhiSetPresentRects(Rects, AreaCount);

    uint64_t Pixels = (uint64_t)F->Width * F->Height;
    R->Coverage = (uint32_t)MinU64((Painted * 100 + Pixels - 1) / Pixels, (uint64_t)100);
}
