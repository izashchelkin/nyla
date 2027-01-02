static void
ResetSearch(frontend_search* Search)
{
    uint32_t Revision = Search->Revision + 1;
    uint64_t* Positions = Search->Positions;
    uint8_t* Text = Search->Text;
    *Search = frontend_search{};
    Search->Revision = Revision;
    Search->Positions = Positions;
    Search->Text = Text;
}

static void
SetScrollRows(viewport* Screen, uint32_t Rows)
{
    Screen->Scroll = Rows;
    Screen->ScrollSubcell = 0;
}

static void
CloseSearch(frontend* App)
{
    frontend_search* Search = &App->Search;
    if (!(Search->Flags & SEARCH_OPEN))
        return;

    ResetSearch(Search);
    Search->Flags |= SEARCH_END_WANTED;
    App->Screen.Generation = 0;
    SetScrollRows(&App->Screen, 0);
    App->Screen.Flags &= ~(VIEW_SELECTING | VIEW_SELECTED);
    App->Screen.SelectionStart = cell_point{};
    App->Screen.SelectionEnd = cell_point{};
    App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
}

static void
ResetSearchOrigin(frontend* App, uint64_t Start)
{
    frontend_search* Search = &App->Search;
    Search->Start = Search->Origin = Start;
    for (uint32_t i = 0; i <= Search->Size; ++i)
        Search->Positions[i] = Start;
}

static void
RefreshSearchOverview(frontend* App)
{
    frontend_search* Search = &App->Search;
    ++Search->OverviewRevision;
    Search->OverviewScanned = Search->OverviewTotal = Search->Matches = Search->MatchIndex = 0;
    SET_FLAG(Search->Flags, SEARCH_OVERVIEW_WANTED, Search->Size != 0);
    memset(Search->Bins, 0, sizeof(Search->Bins));
}

static void
SearchChanged(frontend* App, uint64_t Start)
{
    frontend_search* Search = &App->Search;
    ++Search->Revision;
    Search->Start = Start;
    Search->Scanned = 0;
    Search->Recenter = 0;
    Search->Padding = 0;
    Search->Flags |= SEARCH_WANTED;
    Search->Flags &= ~(SEARCH_FAILED | SEARCH_WRAPPED);
    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
}

static uint32_t
SearchStep(frontend_search* Search, uint32_t At, bool Backward)
{
    if (Backward) {
        if (At)
            --At;

        while (At && (Search->Text[At] & 0xc0) == 0x80)
            --At;
    } else {
        if (At < Search->Size)
            ++At;

        while (At < Search->Size && (Search->Text[At] & 0xc0) == 0x80)
            ++At;
    }

    return At;
}

static bool
SearchWordByte(uint8_t Byte, bool Whitespace)
{
    if (Whitespace)
        return Byte != ' ';

    return Byte >= 128 || (Byte >= 'a' && Byte <= 'z') || (Byte >= 'A' && Byte <= 'Z') ||
           (Byte >= '0' && Byte <= '9') || Byte == '_';
}

static uint32_t
SearchWord(frontend_search* Search, bool Backward, bool Whitespace)
{
    uint32_t At = Search->Cursor;
    bool Word = false;

    while (Backward ? At != 0 : At < Search->Size) {
        uint32_t Next = SearchStep(Search, At, Backward);
        bool Current = SearchWordByte(Search->Text[Backward ? Next : At], Whitespace);
        if (Word && !Current)
            break;

        Word |= Current;
        At = Next;
    }

    return At;
}

static void
SearchReplace(frontend* App, uint32_t First, uint32_t Last, byteview Bytes)
{
    frontend_search* Search = &App->Search;
    DASSERT(First <= Last && Last <= Search->Size && Search->Size - (Last - First) + Bytes.Size <= SEARCH_CAPACITY);
    if (First == Last && !Bytes.Size)
        return;

    uint64_t Start = !Bytes.Size && Last == Search->Size ? Search->Positions[First] :
                     ((Search->Flags & SEARCH_FOUND) != 0) ? Search->First : Search->Origin;
    memmove(Search->Text + First + Bytes.Size, Search->Text + Last, Search->Size - Last);
    if (Bytes.Size)
        memcpy(Search->Text + First, Bytes.Data, Bytes.Size);

    Search->Size = Search->Size - (Last - First) + (uint32_t)Bytes.Size;
    Search->Cursor = First + (uint32_t)Bytes.Size;
    for (uint32_t i = First + 1; i <= Search->Size; ++i)
        Search->Positions[i] = Start;

    SearchChanged(App, Start);
    RefreshSearchOverview(App);
    if (!Search->Size) {
        Search->Flags &= ~(SEARCH_FOUND);
        SetScrollRows(&App->Screen, App->Screen.HistoryRows - (uint32_t)MinU64(Search->Positions[0] / App->Screen.CellCols,
                                                                               (uint64_t)App->Screen.HistoryRows));
    }
}

static void
OpenSearch(frontend* App)
{
    ResetSearch(&App->Search);
    App->Search.Flags |= SEARCH_OPEN | SEARCH_EDITING | SEARCH_BEGIN_WANTED;
    SetScrollRows(&App->Screen, App->Screen.HistoryRows);
    App->SessionPicker.Flags &= ~(SESSION_PICKER_OPEN);
    App->Screen.Flags &= ~(VIEW_SELECTING | VIEW_SELECTED);
    App->Screen.SelectionStart = cell_point{};
    App->Screen.SelectionEnd = cell_point{};
    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
}

static bool
TextKey(key Key)
{
    return Key == Key_Unknown || Key == Key_Space || (Key >= Key_Grave && Key <= Key_Equal) ||
           (Key >= Key_Q && Key <= Key_RightBracket) || (Key >= Key_A && Key <= Key_Apostrophe) ||
           (Key >= Key_Z && Key <= Key_Slash);
}

static bool
SearchKey(frontend* App, key Key, bool Ctrl)
{
    frontend_search* Search = &App->Search;
    bool Shift = App->Input.Keys[Key_LeftShift] || App->Input.Keys[Key_RightShift];
    bool Alt = App->Input.Keys[Key_LeftAlt] || App->Input.Keys[Key_RightAlt];
    bool Modifier = Key == Key_LeftCtrl || Key == Key_RightCtrl || Key == Key_LeftAlt || Key == Key_RightAlt ||
                    Key == Key_LeftShift || Key == Key_RightShift;
    if (!Modifier && (!Ctrl || Key != Key_L))
        Search->Recenter = 0;

    if (Ctrl && Shift && (Key == Key_C || Key == Key_V))
        return false;

    if (Key == Key_Escape) {
        CloseSearch(App);
    } else if (Key == Key_F5) {
        Search->PreviousEpoch = App->Screen.HistoryEpoch;
        Search->Flags &= ~(SEARCH_READY | SEARCH_FOUND);
        Search->Flags |= SEARCH_BEGIN_WANTED;
        Search->Total = 0;
        SetScrollRows(&App->Screen, 0);
        App->Screen.Flags &= ~(VIEW_SELECTING | VIEW_SELECTED);
        App->Screen.SelectionStart = cell_point{};
        App->Screen.SelectionEnd = cell_point{};
        SearchChanged(App, 0);
        RefreshSearchOverview(App);
    } else if (Ctrl && Key == Key_G) {
        if (Search->Flags & SEARCH_EDITING) {
            Search->Flags &= ~(SEARCH_EDITING | SEARCH_FOUND);
            Search->Padding = 0;
            Search->Flags |= SEARCH_WANTED;
            Search->Flags &= ~(SEARCH_FAILED | SEARCH_WRAPPED);
            Search->Size = Search->Cursor = 0;
            ++Search->Revision;
            RefreshSearchOverview(App);
            SetScrollRows(&App->Screen, App->Screen.HistoryRows - (uint32_t)MinU64(Search->Positions[0] / App->Screen.CellCols, (uint64_t)App->Screen.HistoryRows));
        } else {
            CloseSearch(App);
        }
    } else if (Key == Key_Enter) {
        Search->Flags &= ~(SEARCH_EDITING);
    } else if (Ctrl && !Alt && Key == Key_L) {
        if (!(Search->Flags & SEARCH_READY) || !App->Screen.CellCols || !App->Screen.CellRows)
            return true;

        uint32_t Row = (uint32_t)((((Search->Flags & SEARCH_FOUND) != 0) ? Search->First : Search->Origin) / App->Screen.CellCols);
        uint32_t Offset = Search->Recenter == 0 ? App->Screen.CellRows / 2 :
                          Search->Recenter == 1 ? 0 : App->Screen.CellRows - 1;
        SetScrollRows(&App->Screen, App->Screen.HistoryRows - MinU32(Row - MinU32(Row, Offset), App->Screen.HistoryRows));
        Search->Padding = (int32_t)(App->Screen.HistoryRows - App->Screen.Scroll) - (int32_t)Row + (int32_t)Offset;
        Search->Recenter = (Search->Recenter + 1) % 3;
    } else if (Ctrl && (Key == Key_S || Key == Key_R)) {
        if (!(Search->Flags & SEARCH_EDITING)) {
            ResetSearchOrigin(App, (uint64_t)(App->Screen.HistoryRows - MinU32(App->Screen.Scroll, App->Screen.HistoryRows)) * App->Screen.CellCols);
            Search->Flags &= ~(SEARCH_FOUND);
        }

        Search->Flags |= SEARCH_EDITING;
        SET_FLAG(Search->Flags, SEARCH_BACKWARD, Key == Key_R);
        uint64_t Start = ((Search->Flags & SEARCH_FOUND) != 0) ? Search->First : Search->Origin;
        bool Wrapped = ((Search->Flags & SEARCH_FOUND) != 0) && Search->Total && (((Search->Flags & SEARCH_BACKWARD) != 0) ? Start == 0 : Start + 1 == Search->Total);
        if (((Search->Flags & SEARCH_FOUND) != 0) && Search->Total)
            Start = ((Search->Flags & SEARCH_BACKWARD) != 0) ? (Start + Search->Total - 1) % Search->Total : (Start + 1) % Search->Total;

        SearchChanged(App, Start);
        SET_FLAG(Search->Flags, SEARCH_WRAPPED, Wrapped);
    } else if (Alt && Shift && !Ctrl && (Key == Key_Comma || Key == Key_Period)) {
        Search->Padding = 0;
        SetScrollRows(&App->Screen, Key == Key_Comma ? App->Screen.HistoryRows : 0);
    } else if ((Ctrl && !Alt && Key == Key_V) || (Alt && !Ctrl && Key == Key_V) ||
               (!Ctrl && !Alt && (Key == Key_PageUp || Key == Key_PageDown))) {
        Search->Padding = 0;
        uint32_t Rows = App->Screen.Rows;
        bool Backward = Key == Key_PageUp || Alt;
        SetScrollRows(&App->Screen, Backward ? MinU32(App->Screen.HistoryRows, App->Screen.Scroll + Rows)
                                           : App->Screen.Scroll - MinU32(App->Screen.Scroll, Rows));
    } else if (((Search->Flags & SEARCH_EDITING) != 0) && ((Ctrl && (Key == Key_A || Key == Key_E)) ||
                                  (!Alt && (Key == Key_Home || Key == Key_End)))) {
        Search->Cursor = Key == Key_A || Key == Key_Home ? 0 : Search->Size;
    } else if (((Search->Flags & SEARCH_EDITING) != 0) && (((Ctrl || Alt) && (Key == Key_B || Key == Key_F)) ||
                                  Key == Key_ArrowLeft || Key == Key_ArrowRight)) {
        bool Backward = Key == Key_B || Key == Key_ArrowLeft;
        Search->Cursor = Alt || (Ctrl && (Key == Key_ArrowLeft || Key == Key_ArrowRight)) ?
                         SearchWord(Search, Backward, false) : SearchStep(Search, Search->Cursor, Backward);
    } else if (((Search->Flags & SEARCH_EDITING) != 0) && (Key == Key_Backspace || (Ctrl && Key == Key_W))) {
        uint32_t First = Alt || Ctrl ? SearchWord(Search, true, Ctrl && Key == Key_W) :
                                     SearchStep(Search, Search->Cursor, true);
        SearchReplace(App, First, Search->Cursor, byteview{});
    } else if (((Search->Flags & SEARCH_EDITING) != 0) && (Key == Key_Delete || ((Ctrl || Alt) && Key == Key_D))) {
        uint32_t Last = Alt || (Ctrl && Key == Key_Delete) ? SearchWord(Search, false, false) :
                                                          SearchStep(Search, Search->Cursor, false);
        SearchReplace(App, Search->Cursor, Last, byteview{});
    } else if (((Search->Flags & SEARCH_EDITING) != 0) && Ctrl && (Key == Key_K || Key == Key_U)) {
        SearchReplace(App, Key == Key_U ? 0 : Search->Cursor, Key == Key_U ? Search->Cursor : Search->Size, byteview{});
    } else {
        return !(Search->Flags & SEARCH_EDITING) || !TextKey(Key) || Ctrl || App->Input.Keys[Key_LeftAlt] || App->Input.Keys[Key_RightAlt];
    }

    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;

    return true;
}

static void
SearchStatusRow(frontend* App, decoded_cell* Cells)
{
    frontend_search* Search = &App->Search;
    uint16_t Bg = ((Search->Flags & SEARCH_FAILED) != 0) ? CELL_STATUS_FAIL_BG : CELL_STATUS_BG;
    char Count[40];
    char Index[12];
    if (Search->MatchIndex || ((Search->Flags & SEARCH_FAILED) != 0))
        snprintf(Index, sizeof(Index), "%u", Search->MatchIndex);
    else
        memcpy(Index, "?", 2);

    uint32_t CountSize = Search->Size ? (uint32_t)snprintf(Count, sizeof(Count), " %s / %u%s ", Index, Search->Matches,
        !Search->OverviewTotal || Search->OverviewScanned < Search->OverviewTotal ? "+" : "") : 0;
    uint32_t QueryCols = App->Screen.Cols > CountSize + 2 ? App->Screen.Cols - CountSize : App->Screen.Cols;
    for (uint32_t Col = 0; Col < App->Screen.Cols; ++Col)
        Cells[Col] = decoded_cell{Col >= QueryCols ? (uint32_t)(uint8_t)Count[Col - QueryCols] : 32u, CELL_DEFAULT_FG, Bg, 0};

    char Text[SEARCH_CAPACITY + 100];
    uint32_t Prefix = (uint32_t)snprintf(Text, sizeof(Text), "%s%s%s: ", ((Search->Flags & SEARCH_FAILED) != 0) ? "Failing " : "",
        ((Search->Flags & SEARCH_WRAPPED) != 0) ? "Wrapped " : "", ((Search->Flags & SEARCH_EDITING) != 0) ? (((Search->Flags & SEARCH_BACKWARD) != 0) ? "I-search backward" : "I-search") : "Snapshot (C-g returns)");
    memcpy(Text + Prefix, Search->Text, Search->Size);
    uint32_t Size = Prefix + Search->Size;
    uint32_t Cursor = Prefix + Search->Cursor;
    uint32_t CursorCol = 0;
    for (uint32_t i = 0; i < Cursor; ++i)
        CursorCol += ((uint8_t)Text[i] & 0xc0) != 0x80;

    uint32_t First = ((Search->Flags & SEARCH_EDITING) != 0) && CursorCol >= QueryCols ? CursorCol - QueryCols + 1 : 0;
    uint32_t At = 0;
    for (uint32_t Col = 0; At <= Size && Col < First + QueryCols; ++Col) {
        bool Caret = ((Search->Flags & SEARCH_EDITING) != 0) && At == Cursor;
        bool End = At == Size;
        uint32_t Cp = ' ';
        if (!End) {
            Cp = (uint8_t)Text[At++];
            uint32_t Need = Cp >= 0xf0 ? 3 : Cp >= 0xe0 ? 2 : Cp >= 0xc0 ? 1 : 0;
            if (Need)
                Cp &= (1u << (6 - Need)) - 1;

            while (Need-- && At < Size)
                Cp = (Cp << 6) | ((uint8_t)Text[At++] & 63);
        }

        if (Col >= First)
            Cells[Col - First] = decoded_cell{Cp, Caret ? Bg : CELL_DEFAULT_FG, Caret ? CELL_DEFAULT_FG : Bg, 0};

        if (End)
            break;
    }
}
