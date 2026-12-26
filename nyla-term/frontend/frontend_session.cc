static bool
PickerOpen(frontend* App)
{
    return ((App->SessionPicker.Flags & SESSION_PICKER_OPEN) != 0) || ((App->BackendPicker.Flags & BACKEND_PICKER_OPEN) != 0) ||
           ((App->SettingsPicker.Flags & SETTINGS_PICKER_OPEN) != 0);
}

static bool
AcceptInput(frontend* App)
{
    session_state* W = &App->SessionState;

    return ((W->Flags & SESSION_READY) != 0) && !(W->Flags & SESSION_SYNCING) && !(W->Flags & SESSION_SIZE_MISMATCH) && !PickerOpen(App) && !(App->Clipboard.Flags & CLIPBOARD_PASTE_CONFIRM) && !(App->Renderer.Flags & RENDERER_LIVE_RESIZE);
}

static void
ResetView(frontend* App)
{
    CloseSearch(App);
    frontend_renderer* Renderer = &App->Renderer;
    viewport* Screen = &App->Screen;
    Screen->Generation = Screen->Revision = Screen->HistorySequence = Screen->HistoryEpoch = 0;
    SetScrollRows(Screen, 0);
    Screen->HistoryRows = Screen->PublishedScroll = 0;
    Screen->ExtraRow = false;
    App->SessionState.ObservedScroll = 0;
    Screen->Flags &= ~(VIEW_SELECTING | VIEW_SELECTED);
    Screen->SelectionStart = cell_point{};
    Screen->SelectionEnd = cell_point{};
    Renderer->CopyStart = 0;
    Screen->Flags &= ~(VIEW_SCROLLBAR_PRESSED | VIEW_SCROLLBAR_DRAGGING);
    Screen->ScrollbarGrab = 0;
    App->Clipboard.Flags &= ~(CLIPBOARD_WANTED | CLIPBOARD_PRIMARY_WANTED);
    App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
    Renderer->Flags |= RENDERER_DIRTY | RENDERER_URGENT;
}

static void
RequestViewResize(frontend* App)
{
    if (App->Search.Flags & SEARCH_OPEN)
        return;

    App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;

    if (PickerOpen(App))
        return;

    session_state* W = &App->SessionState;
    SET_FLAG(W->Flags, SESSION_RESIZE_WANTED | SESSION_SYNCING, W->SessionId != 0);
    W->Flags &= ~(SESSION_SIZE_MISMATCH);
}

static void
DiscardInput(frontend* App)
{
    App->Input.Begin = App->Input.End = 0;
    App->Input.SegmentBegin = App->Input.SegmentEnd = 0;
    ++App->Input.Epoch;
}

static void
RefreshStatus(frontend* App)
{
    frontend_status* Status = &App->Status;
    session_state* W = &App->SessionState;
    backend_picker* P = &App->BackendPicker;
    Status->Size = (uint32_t)snprintf(Status->Text, STATUS_CAPACITY, " [%s]", P->Items[P->Current].Name);
    Status->Prefix = Status->Size;
    Status->Start = Status->End = 0;

    for (uint32_t i = 0; i < W->SessionCount; ++i) {
        uint32_t Start = Status->Size;
        int Length = snprintf(Status->Text + Start, STATUS_CAPACITY - Start, "  @%u:%s ", W->Sessions[i].Id, W->Sessions[i].Name);
        if (Length > 0)
            Status->Size += MinU32((uint32_t)Length, (uint32_t)STATUS_CAPACITY - Start - 1);

        if (W->Sessions[i].Id == W->SessionId) {
            Status->Start = Start;
            Status->End = Status->Size;
        }
    }

    App->Renderer.Flags |= RENDERER_DIRTY;
}

static void
SelectSession(frontend* App, uint32_t Choice)
{
    session_state* W = &App->SessionState;
    if (Choice >= W->SessionCount)
        return;

    App->SessionPicker.Choice = Choice;

    if (W->SessionId != W->Sessions[Choice].Id)
        ResetView(App);

    W->SessionId = W->Sessions[Choice].Id;
    W->Flags &= ~(SESSION_RESIZE_WANTED | SESSION_SIZE_MISMATCH);
    W->Flags |= SESSION_SELECT_PENDING | SESSION_SYNCING | SESSION_SUBSCRIPTION_WANTED;
    RefreshStatus(App);
}

static void
InitSessionState(frontend* App, startup_result* Startup)
{
    App->Scratch = Startup->Scratch;
    Startup->Scratch = alloc{};
    App->Connection = Startup->Connection;
    App->Connection.Scratch = &App->Scratch;
    Startup->Connection = connection{};
    InitConnection(&Startup->Connection, &Startup->Scratch);
    SET_FLAG(App->Flags, APP_COMMAND_MODE, Startup->CommandMode);

    backend_picker* P = &App->BackendPicker;
    *P->Store = *Startup->Store;
    P->Items[0] = *Startup->Profile;
    P->Count = 1;
    RefreshProfiles(P->Store, P->Items, &P->Count, PROFILE_CAPACITY);
    App->SessionState.Flags |= SESSION_INITIAL;
    SET_FLAG(App->SessionPicker.Flags, SESSION_PICKER_OPEN, !(App->Flags & APP_COMMAND_MODE));
    RefreshStatus(App);
}

static void
ProfileSwitch(frontend* App, uint32_t Index, bool Create)
{
    backend_picker* P = &App->BackendPicker;
    if (Index >= P->Count)
        return;

    if (Index == P->Current && ConnectionConnected(&App->Connection) && !Create) {
        P->Flags &= ~(BACKEND_PICKER_OPEN);
        SET_FLAG(App->SessionPicker.Flags, SESSION_PICKER_OPEN, !(App->SessionState.Flags & SESSION_READY));
        App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
        return;
    }

    P->Items[P->Current].LastSessionId = App->SessionState.SessionId;
    ResetView(App);
    Disconnect(&App->Connection);
    P->Current = Index;
    P->Flags = 0;
    P->Error[0] = 0;
    session_info* Sessions = App->SessionState.Sessions;
    memset(&App->SessionState, 0, sizeof(App->SessionState));
    App->SessionState.Sessions = Sessions;
    App->SessionPicker = session_picker{};
    App->SessionState.Flags |= SESSION_INITIAL;
    SET_FLAG(App->SessionState.Flags, SESSION_CREATE_WANTED, Create);
    App->SessionState.SessionId = P->Items[Index].LastSessionId;
    SET_FLAG(App->SessionState.Flags, SESSION_SELECT_PENDING, App->SessionState.SessionId != 0);
    App->SessionState.Flags |= SESSION_SYNCING;
    App->SessionState.ConnectUntil = GetMonoTimeMicros() + 5000000;
    DiscardInput(App);
    RefreshStatus(App);
}

static bool
ConnectStep(frontend* App)
{
    session_state* W = &App->SessionState;

    if (ConnectionConnected(&App->Connection))
        return true;

    uint64_t Now = GetMonoTimeMicros();

    if (!W->ConnectUntil)
        return false;

    if (Now < W->ConnectAt)
        return false;

    W->ConnectAt = Now + 10000;

    char* Endpoint = App->BackendPicker.Items[App->BackendPicker.Current].Endpoint;
    backend_connect_result Result = ConnectBackend(&App->Connection, Endpoint);
    if (Result == BackendConnected) {
        W->ConnectUntil = 0;
        W->SnapshotAck = 0;
        App->BackendPicker.Error[0] = 0;
        App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;

        return true;
    }

    if (Result == BackendConnectFailed || Now >= W->ConnectUntil) {
        W->ConnectUntil = 0;
        W->Flags &= ~(SESSION_SYNCING);
        App->SessionPicker.Flags |= SESSION_PICKER_OPEN;
        snprintf(App->BackendPicker.Error, PICKER_ERROR_CAPACITY, "Unable to connect; C-o opens backends");
        App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
    }

    return false;
}

static void
ApplyTitle(viewport* Screen, snapshot_header* Snapshot)
{
    byteview Title{(uint8_t*)Snapshot + Snapshot->NameOffset, Snapshot->NameSize};

    if (Screen->TitleSize != Title.Size || memcmp(Screen->Title, Title.Data, Title.Size)) {
        memcpy(Screen->Title, Title.Data, Title.Size);
        Screen->TitleSize = Title.Size;
        Screen->Flags |= VIEW_TITLE_DIRTY;
    }
}

static void
ApplyModes(viewport* Screen, snapshot_header* Snapshot)
{
    SET_FLAG(Screen->Flags, VIEW_IN_ALT_SCREEN, (Snapshot->Flags & SNAPSHOT_ALT_SCREEN) != 0);
    Screen->CursorCol = Snapshot->CursorCol;
    Screen->CursorRow = Snapshot->CursorRow;
    Screen->CursorStyle = (cursor_style)Snapshot->CursorStyle;
    SET_FLAG(Screen->Flags, VIEW_CURSOR_VISIBLE, (Snapshot->Flags & SNAPSHOT_CURSOR_VISIBLE) != 0);
    SET_FLAG(Screen->Flags, VIEW_APPLICATION_CURSOR_KEYS, (Snapshot->Flags & SNAPSHOT_APPLICATION_CURSOR) != 0);
    SET_FLAG(Screen->Flags, VIEW_BRACKETED_PASTE, (Snapshot->Flags & SNAPSHOT_BRACKETED_PASTE) != 0);
    SET_FLAG(Screen->Flags, VIEW_FOCUS_REPORTING, (Snapshot->Flags & SNAPSHOT_FOCUS_REPORTING) != 0);
    SET_FLAG(Screen->Flags, VIEW_WIN32_INPUT, (Snapshot->Flags & SNAPSHOT_WIN32_INPUT) != 0);
    Screen->MouseMode = (mouse_mode)Snapshot->MouseMode;
    Screen->MouseFormat = (mouse_format)Snapshot->MouseFormat;
}

static bool
PointBefore(cell_point A, cell_point B)
{
    return A.Row < B.Row || (A.Row == B.Row && A.Col < B.Col);
}

static cell_point
SelectionFirst(viewport* S)
{
    return PointBefore(S->SelectionEnd, S->SelectionStart) ? S->SelectionEnd : S->SelectionStart;
}

static uint32_t
ContentLeft(frontend* App)
{
    return ContentPadding(&App->Renderer) + App->Renderer.Font->CellWidth;
}

static uint32_t
ContentTop(frontend* App)
{
    return ContentPadding(&App->Renderer) + App->Renderer.Font->CellHeight;
}

static float
ScrollOffset(frontend* App)
{
    viewport* Screen = &App->Screen;
    if (!Screen->ExtraRow || PickerOpen(App) || (App->Clipboard.Flags & CLIPBOARD_PASTE_CONFIRM) ||
        (App->SessionState.Flags & SESSION_SIZE_MISMATCH))
        return 0;

    double Rows = (double)Screen->Scroll - Screen->PublishedScroll + Screen->ScrollSubcell;
    return (float)ClampF64(Rows, -1.0, 0.0) * App->Renderer.Font->CellHeight;
}

static int32_t
ViewRow(frontend* App, uint32_t Row)
{
    return (int32_t)Row - (((App->Search.Flags & SEARCH_OPEN) != 0) && App->Screen.Scroll == App->Screen.PublishedScroll ? App->Search.Padding : 0);
}

static uint64_t
ViewTop(viewport* S)
{
    uint32_t History = ((S->Flags & VIEW_IN_ALT_SCREEN) != 0) ? 0 : S->HistoryRows;

    return S->HistorySequence - MinU32(S->PublishedScroll, History);
}

static cell_point
SelectionPoint(frontend* App, int32_t X, int32_t Y)
{
    frontend_renderer* Renderer = &App->Renderer;
    viewport* S = &App->Screen;
    uint32_t Col = (uint32_t)MaxI32(0, MinI32((X - (int32_t)ContentLeft(App)) / (int32_t)Renderer->Font->CellWidth, (int32_t)MinI32(S->Cols, S->CellCols) - 1));
    int32_t PixelY = ClampI32(Y - (int32_t)ContentTop(App), 0, (int32_t)(S->Rows * Renderer->Font->CellHeight) - 1);
    int32_t CellRow = (int32_t)floor((PixelY + 0.5f - ScrollOffset(App)) / Renderer->Font->CellHeight);
    uint32_t Row = (uint32_t)ClampI32(CellRow, 0, (int32_t)(S->CellRows + S->ExtraRow) - 1);

    Row = (uint32_t)MaxI32(0, MinI32(ViewRow(App, Row), (int32_t)(S->CellRows + S->ExtraRow) - 1));

    return cell_point{ViewTop(S) + Row, Col};
}

static uint32_t
SelectionClass(viewport* S, uint64_t At)
{
    while (At && (S->Cells[At].Attrs & Attr_Continuation))
        --At;

    uint32_t Cp = S->Cells[At].Codepoint;
    if (Cp == ' ' || Cp == '\t' || (S->Cells[At].Attrs & Attr_WrapPadding))
        return 0;

    return Cp >= 128 || (Cp >= 'a' && Cp <= 'z') || (Cp >= 'A' && Cp <= 'Z') ||
           (Cp >= '0' && Cp <= '9') || Cp == '_' ? 1 : 2;
}

static void
SelectionRange(frontend* App, cell_point Point, cell_point* First, cell_point* Last)
{
    viewport* S = &App->Screen;
    uint64_t Top = ViewTop(S);
    uint64_t Count = (uint64_t)(S->CellRows + S->ExtraRow) * S->CellCols;
    uint64_t At = Point.Row < Top ? 0 : MinU64((Point.Row - Top) * S->CellCols + Point.Col, Count - 1);
    uint64_t Begin = At, End = At;
    uint32_t Clicks = App->Input.SelectionClicks;

    if (Clicks == 3) {
        Begin -= Begin % S->CellCols;
        End += S->CellCols - 1 - End % S->CellCols;

        while (Begin && S->Wrapped[Begin / S->CellCols - 1])
            Begin -= S->CellCols;

        while (End + 1 < Count && S->Wrapped[End / S->CellCols])
            End += S->CellCols;
    } else if (Clicks == 2) {
        uint32_t Class = SelectionClass(S, At);
        while (Begin && (Begin % S->CellCols || S->Wrapped[Begin / S->CellCols - 1]) && SelectionClass(S, Begin - 1) == Class)
            --Begin;

        while (End + 1 < Count && ((End + 1) % S->CellCols || S->Wrapped[End / S->CellCols]) && SelectionClass(S, End + 1) == Class)
            ++End;
    }

    *First = cell_point{Top + Begin / S->CellCols, (uint32_t)(Begin % S->CellCols)};
    *Last = cell_point{Top + End / S->CellCols, (uint32_t)(End % S->CellCols)};
}

static void
ExtendSelection(frontend* App, cell_point Point)
{
    viewport* S = &App->Screen;
    cell_point First, Last;
    SelectionRange(App, Point, &First, &Last);

    bool Backward = PointBefore(First, S->SelectionAnchor);
    S->SelectionStart = Backward ? S->SelectionAnchorEnd : S->SelectionAnchor;
    S->SelectionEnd = Backward ? First : Last;
}

static void
ApplySnapshot(frontend* App, snapshot_header* Snapshot)
{
    if (Snapshot->Theme != App->Renderer.Theme)
        App->Connection.Flags |= CONNECTION_PALETTE_WANTED;

    bool Frozen = (Snapshot->Flags & SNAPSHOT_FROZEN) != 0;
    if (Frozen != ((App->Search.Flags & SEARCH_OPEN) != 0))
        return;

    if (Frozen && (((App->Search.Flags & SEARCH_BEGIN_WANTED) != 0) || (((App->Connection.Flags & CONNECTION_PENDING) != 0) && App->Connection.Request->Operation == RequestSearchBegin)))
        return;

    if (Frozen && ((App->Search.Flags & SEARCH_READY) != 0) && Snapshot->SearchRevision != App->Search.OverviewRevision)
        return;

    bool SearchOpened = Frozen && !(App->Search.Flags & SEARCH_READY);
    if (Frozen && !(App->Search.Flags & SEARCH_READY)) {
        frontend_search* Search = &App->Search;
        if (Snapshot->HistoryEpoch == Search->PreviousEpoch)
            return;

        Search->Flags |= SEARCH_READY;
        ResetSearchOrigin(App, 0);
    }

    session_picker* SessionPicker = &App->SessionPicker;
    frontend_renderer* Renderer = &App->Renderer;
    viewport* Screen = &App->Screen;
    session_state* W = &App->SessionState;
    bool ListChanged = W->SessionCount != Snapshot->SessionCount;
    snapshot_session* Sessions = SnapshotSessions(Snapshot);

    for (uint32_t i = 0; i < Snapshot->SessionCount; ++i) {
        snapshot_session* Source = Sessions + i;
        session_info* Target = W->Sessions + i;
        uint8_t* Name = (uint8_t*)Snapshot + Source->NameOffset;
        ListChanged |= Target->Id != Source->Id || Target->Pid != Source->Pid || strlen(Target->Name) != Source->NameSize ||
                       memcmp(Target->Name, Name, Source->NameSize);

        Target->Id = Source->Id;
        Target->Pid = Source->Pid;
        memcpy(Target->Name, Name, Source->NameSize);
        Target->Name[Source->NameSize] = 0;
    }

    W->SessionCount = Snapshot->SessionCount;

    bool Found = false;

    for (uint32_t i = 0; i < W->SessionCount; ++i) {
        if (W->Sessions[i].Id == W->SessionId) {
            SessionPicker->Choice = i;
            Found = true;
        }
    }

    if (((App->Flags & APP_COMMAND_MODE) != 0) && !W->SessionCount && (Snapshot->Flags & SNAPSHOT_CHILD_EXITED)) {
        App->Flags |= APP_QUIT;
        return;
    }

    if (W->Flags & SESSION_INITIAL) {
        if (W->Flags & SESSION_CREATE_WANTED)
            return;

        W->Flags &= ~(SESSION_INITIAL);

        if (W->SessionCount) {
            uint32_t Choice = 0;

            for (uint32_t i = 0; i < W->SessionCount; ++i) {
                if (W->Sessions[i].Id == W->SessionId)
                    Choice = i;
            }

            SelectSession(App, Choice);

            if (!(SessionPicker->Flags & SESSION_PICKER_OPEN))
                RequestViewResize(App);
        } else {
            W->SessionId = 0;
            W->Flags &= ~(SESSION_READY | SESSION_SYNCING);
            SET_FLAG(SessionPicker->Flags, SESSION_PICKER_OPEN, !(App->Flags & APP_COMMAND_MODE));
        }

        RefreshStatus(App);
        return;
    }

    if (!Found && !(W->Flags & SESSION_CREATE_WANTED) && !(W->Flags & SESSION_SELECT_PENDING)) {
        if (((App->Flags & APP_COMMAND_MODE) != 0) && (Snapshot->Flags & SNAPSHOT_CHILD_EXITED)) {
            App->Flags |= APP_QUIT;
            return;
        }

        if (W->SessionCount) {
            SelectSession(App, MinI32(SessionPicker->Choice, W->SessionCount - 1));

            if (!(SessionPicker->Flags & SESSION_PICKER_OPEN))
                RequestViewResize(App);

            return;
        }

        if (W->SessionId || ((W->Flags & SESSION_READY) != 0))
            ResetView(App);

        W->SessionId = SessionPicker->Choice = 0;
        W->Flags &= ~(SESSION_READY | SESSION_SYNCING | SESSION_SIZE_MISMATCH);
        SessionPicker->Flags |= SESSION_PICKER_OPEN;
        DiscardInput(App);
    }

    if (ListChanged)
        RefreshStatus(App);

    if (!W->SessionId)
        return;

    if (Snapshot->SessionId != W->SessionId)
        return;

    if (W->Flags & SESSION_SELECT_PENDING)
        return;

    bool Mismatch = !Frozen && (Snapshot->Cols != Screen->Cols || Snapshot->Rows != Screen->Rows);
    if (Mismatch && !(W->Flags & SESSION_RESIZE_WANTED))
        W->Flags &= ~(SESSION_SYNCING);

    bool SizeConflict = Mismatch && !(W->Flags & SESSION_SYNCING);
    if (((W->Flags & SESSION_SIZE_MISMATCH) != 0) != SizeConflict) {
        SET_FLAG(W->Flags, SESSION_SIZE_MISMATCH, SizeConflict);
        Renderer->Flags |= RENDERER_DIRTY | RENDERER_URGENT;
    }

    ApplyTitle(Screen, Snapshot);

    bool ViewChanged = Screen->CellCols != Snapshot->Cols || Screen->CellRows != Snapshot->Rows;
    bool ExtraChanged = Screen->ExtraRow != ((Snapshot->Flags & SNAPSHOT_EXTRA_ROW) != 0);
    bool ContentChanged = Screen->Revision != Snapshot->SessionRevision || !Screen->Generation;
    bool Changed = ViewChanged || ExtraChanged || ContentChanged || Screen->PublishedScroll != Snapshot->ScrollOffset;
    bool HistoryUnchanged = !ViewChanged && !ExtraChanged && !Frozen && Screen->Generation && !(Screen->Flags & VIEW_IN_ALT_SCREEN) &&
                            HistoryViewMatches(Snapshot, W->SessionId, Screen->CellCols, Screen->CellRows,
                                               Screen->HistoryEpoch, Screen->HistorySequence, Screen->PublishedScroll);

    bool SelectionLost = Screen->HistoryEpoch != Snapshot->HistoryEpoch ||
                         SelectionFirst(Screen).Row < Snapshot->HistorySequence - Snapshot->ScrollbackRows;

    if (Changed) {
        if (ViewChanged) {
            if (!Screen->CellAlloc.Begin)
                Screen->CellAlloc = AllocAlloc(MEMCHUNK_SIZE);

            RewindAlloc(&Screen->CellAlloc);

            uint64_t Count = (uint64_t)Snapshot->Cols * (Snapshot->Rows + 1);
            Screen->Cells = PUSH_ALLOC_UNINITIALIZED(&Screen->CellAlloc, decoded_cell, Count);
            Screen->CellCols = Snapshot->Cols;
            Screen->CellRows = Snapshot->Rows;
        }

        Screen->ExtraRow = ((Snapshot->Flags & SNAPSHOT_EXTRA_ROW) != 0);

        for (uint64_t i = 0; !HistoryUnchanged && i < ((uint64_t)Screen->CellCols * SnapshotRowCount(Snapshot)); ++i)
            Screen->Cells[i] = SnapshotCell(Snapshot, i);

        ApplyModes(Screen, Snapshot);

        if (Screen->Flags & VIEW_IN_ALT_SCREEN)
            Screen->Flags &= ~(VIEW_SCROLLBAR_PRESSED | VIEW_SCROLLBAR_DRAGGING);

        if (!HistoryUnchanged)
            Renderer->Flags |= RENDERER_DIRTY;

        if (SelectionLost) {
            if (Screen->Flags & VIEW_SELECTED)
                Renderer->Flags |= RENDERER_DIRTY;
            Screen->Flags &= ~(VIEW_SELECTING | VIEW_SELECTED);
        }

        if ((App->Input.Flags & INPUT_FEEDBACK_PENDING) || ((W->Flags & SESSION_SYNCING) != 0)) {
            Renderer->Flags |= RENDERER_URGENT;
            App->Input.Flags &= ~INPUT_FEEDBACK_PENDING;
        }
    }

    bool Scrolled = Screen->PublishedScroll != Snapshot->ScrollOffset;
    if (Screen->HistoryRows != Snapshot->ScrollbackRows || Scrolled)
        Renderer->Flags |= RENDERER_REDRAW;

    uint64_t HistoryEpoch = Snapshot->HistoryEpoch;
    if (Frozen && ViewChanged)
        Screen->Scroll = Snapshot->ScrollOffset;

    if (Screen->Scroll && Screen->Generation && HistoryEpoch == Screen->HistoryEpoch && Snapshot->HistorySequence >= Screen->HistorySequence)
        Screen->Scroll = (uint32_t)MinU64((uint64_t)Snapshot->ScrollbackRows,
                                          Screen->Scroll + Snapshot->HistorySequence - Screen->HistorySequence);

    Screen->Scroll = ((Screen->Flags & VIEW_IN_ALT_SCREEN) != 0) ? 0 : MinU32(Screen->Scroll, Snapshot->ScrollbackRows);
    if (!Screen->Scroll || HistoryEpoch != Screen->HistoryEpoch)
        Screen->ScrollSubcell = 0;

    Screen->HistorySequence = Snapshot->HistorySequence;
    Screen->HistoryEpoch = HistoryEpoch;
    Screen->HistoryRows = Snapshot->ScrollbackRows;
    Screen->Generation = Snapshot->Generation;
    Screen->Revision = Snapshot->SessionRevision;
    Screen->PublishedScroll = Snapshot->ScrollOffset;

    if (SearchOpened) {
        Screen->Scroll = Snapshot->ScrollbackRows;
        W->Flags |= SESSION_SUBSCRIPTION_WANTED;
    }

    memcpy(Screen->Wrapped, SnapshotWrapped(Snapshot), SnapshotRowCount(Snapshot));
    W->Flags |= SESSION_READY;

    if (Scrolled && (App->Input.Flags & INPUT_SELECTION_SCROLLED)) {
        App->Input.Flags &= ~INPUT_SELECTION_SCROLLED;
        if (Screen->Flags & VIEW_SELECTING) {
            ExtendSelection(App, SelectionPoint(App, App->Input.SelectionX, App->Input.SelectionY));
            Renderer->Flags |= RENDERER_DIRTY | RENDERER_URGENT;
        }
    }

    if (!Mismatch && !(W->Flags & SESSION_RESIZE_WANTED)) {
        bool WasSyncing = ((W->Flags & SESSION_SYNCING) != 0);
        W->Flags &= ~(SESSION_SYNCING);

        if (WasSyncing)
            RefreshStatus(App);
    }
}

static void
ConnectionLost(frontend* App)
{
    ResetView(App);
    Disconnect(&App->Connection);

    session_state* W = &App->SessionState;
    W->SnapshotAck = 0;
    App->SessionPicker = session_picker{};
    App->SessionPicker.Flags |= SESSION_PICKER_OPEN;
    W->SessionCount = W->SessionId = 0;
    W->Flags &= (SESSION_INITIAL | SESSION_SUBSCRIPTION_WANTED);
    W->KillWanted = 0;
    DiscardInput(App);
    snprintf(App->BackendPicker.Error, PICKER_ERROR_CAPACITY, "Backend connection lost; C-x retries, C-o opens backends");
    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
    RefreshStatus(App);
}

static float3
LinearRgb(uint32_t Rgb)
{
    float Linear[3];
    for (uint32_t i = 0; i < COUNT(Linear); ++i) {
        float V = ((Rgb >> (16 - i * 8)) & 255) / 255.0f;
        Linear[i] = V <= 0.04045f ? V / 12.92f : powf((V + 0.055f) / 1.055f, 2.4f);
    }

    return float3{Linear[0], Linear[1], Linear[2]};
}

static void
SetPalette(frontend* App, uint32_t Theme, uint8_t* Data)
{
    frontend_renderer* Renderer = &App->Renderer;
    Renderer->Theme = Theme;
    if (!memcmp(Renderer->Palette, Data, THEME_SIZE))
        return;

    memcpy(Renderer->Palette, Data, THEME_SIZE);
    Renderer->ClearColor = LinearRgb(PaletteRgb(Renderer->Palette, CELL_DEFAULT_BG));
    Renderer->SheetColor = LinearRgb(PaletteRgb(Renderer->Palette, CELL_STATUS_INACTIVE_BG));
    Renderer->Flags &= ~RENDERER_CONTENT_VALID;
    Renderer->Flags |= RENDERER_DIRTY | RENDERER_URGENT;
}

static cell_point
SelectionLast(viewport* S)
{
    return PointBefore(S->SelectionEnd, S->SelectionStart) ? S->SelectionStart : S->SelectionEnd;
}

static copy_range
SelectionCopyRange(viewport* S)
{
    cell_point First = SelectionFirst(S);
    cell_point Last = SelectionLast(S);

    return copy_range{First.Row, Last.Row, First.Col, Last.Col, S->HistoryEpoch};
}

static bool
PublishCopy(frontend* App, uint8_t* Data, uint32_t Size)
{
    frontend_clipboard* Clipboard = &App->Clipboard;
    DASSERT(Size <= MAX_COPY_SIZE);

    if (Data != Clipboard->Data)
        memcpy(Clipboard->Data, Data, Size);

    Clipboard->Size = Size;
    return WinSetClipboard(byteview{Data, Size}, WindowClipboard_Clipboard);
}

static void
ConfirmCopy(frontend* App, uint32_t Size)
{
    if (!Size)
        return;

    App->Renderer.CopyStart = GetMonoTimeMicros();
    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
}

static bool
CompleteFrontendRequest(frontend* App)
{
    connection* Connection = &App->Connection;
    session_state* W = &App->SessionState;
    response_status Status = Connection->Response.Status;
    if (Status == StatusInvalid) {
        ConnectionLost(App);
        return false;
    }

    if (Status == StatusFailed) {
        snprintf(App->BackendPicker.Error, PICKER_ERROR_CAPACITY, "Backend could not complete the request");
        App->SessionPicker.Flags |= SESSION_PICKER_OPEN;
        W->Flags &= ~(SESSION_SYNCING);
        App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
    }

    switch (Connection->Request->Operation) {
    case RequestInput: {
        if (Status == StatusBusy) {
            App->Input.RetryAt = GetMonoTimeMicros() + 1000;
        } else if (App->Input.RequestEpoch == App->Input.Epoch) {
            input* Input = &App->Input;
            input_segment* Segment = Input->Segments + Input->SegmentBegin % INPUT_SEGMENT_CAPACITY;
            DASSERT(Input->SegmentBegin != Input->SegmentEnd && Segment->Size >= Connection->Request->Size);

            Input->Begin += Connection->Request->Size;
            Segment->Size -= Connection->Request->Size;

            if (Status == StatusSizeMismatch || Status == StatusExited) {
                Input->Begin += Segment->Size;
                Segment->Size = 0;

                if (Status == StatusSizeMismatch && Connection->Request->SessionId == W->SessionId && !(W->Flags & SESSION_SYNCING)) {
                    W->Flags |= SESSION_SIZE_MISMATCH;
                    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
                }
            }

            if (!Segment->Size)
                ++Input->SegmentBegin;

            if (Input->Begin == Input->End)
                DiscardInput(App);
        }
    } break;

    case RequestSearchBegin: {
        if (App->Search.Flags & SEARCH_OPEN) {
            if (Status == StatusOk) {
                App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
            } else {
                CloseSearch(App);
            }
        }
    } break;

    case RequestSearch: {
        frontend_search* Search = &App->Search;
        if (!(Search->Flags & SEARCH_OPEN) || Search->Revision != Search->RequestRevision)
            break;

        if (Status != StatusOk) {
            CloseSearch(App);
            break;
        }

        search_result Result{};
        memcpy(&Result, Connection->Payload, sizeof(Result));
        if (!Result.Total || Result.Total > MAX_COLS * (10000u + MAX_ROWS) || Result.Scanned > Result.Total ||
            Result.Next >= Result.Total || Result.Found > 1 || Result.Wrapped > 1 ||
            (Result.Found && (Result.First > Result.Last || Result.Last >= Result.Total))) {
            ConnectionLost(App);
            return false;
        }

        Search->Total = Result.Total;
        SET_FLAG(Search->Flags, SEARCH_WRAPPED, ((Search->Flags & SEARCH_WRAPPED) != 0) | ( Result.Wrapped != 0));
        Search->Scanned = Result.Scanned;
        Search->Start = Result.Next;
        SET_FLAG(Search->Flags, SEARCH_WANTED, !Result.Found && Result.Scanned < Result.Total);
        SET_FLAG(Search->Flags, SEARCH_FAILED, Search->Size && !Result.Found && !(Search->Flags & SEARCH_WANTED));

        if (Result.Found) {
            Search->First = Search->Positions[Search->Size] = Result.First;
            Search->Last = Result.Last;
            Search->Flags |= SEARCH_FOUND;
            uint32_t Row = (uint32_t)(Result.First / App->Screen.CellCols);
            SetScrollRows(&App->Screen, App->Screen.HistoryRows - MinU32(Row, App->Screen.HistoryRows));
            App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
        }

        Search->MatchIndex = ((Search->Flags & SEARCH_FAILED) != 0) ? 0 : Result.Index;
        App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
    } break;

    case RequestSearchEnd: {
        App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
        RequestViewResize(App);
    } break;

    case RequestSearchOverview: {
        frontend_search* Search = &App->Search;
        if (!(Search->Flags & SEARCH_OPEN) || !(Search->Flags & SEARCH_READY) || Search->OverviewRevision != Search->OverviewRequestRevision)
            break;

        if (Status != StatusOk) {
            CloseSearch(App);
            break;
        }

        search_overview Result{};
        memcpy(&Result, Connection->Payload, sizeof(Result));
        if (!Result.Total || Result.Total > MAX_COLS * (10000u + MAX_ROWS) ||
            (Search->OverviewTotal && Result.Total != Search->OverviewTotal) || Result.Scanned <= Search->OverviewScanned ||
            Result.Scanned > Result.Total ||
            Result.Matches > Result.Scanned - Search->OverviewScanned) {
            ConnectionLost(App);
            return false;
        }

        Search->OverviewTotal = Result.Total;
        Search->OverviewScanned = Result.Scanned;
        Search->Matches += Result.Matches;
        for (uint32_t i = 0; i < sizeof(Result.Bins); ++i)
            Search->Bins[i] |= Result.Bins[i];

        SET_FLAG(Search->Flags, SEARCH_OVERVIEW_WANTED, Result.Scanned < Result.Total);
        Search->MatchIndex = ((Search->Flags & SEARCH_FAILED) != 0) ? 0 : Result.Index;
        App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
    } break;

    case RequestCopySelection: {
        if (Status != StatusOk || !(App->Screen.Flags & VIEW_SELECTED) || Connection->Request->SessionId != W->SessionId)
            break;

        if (App->Clipboard.Flags & CLIPBOARD_PRIMARY_REQUESTED) {
            WinSetClipboard(byteview{Connection->Payload, Connection->PayloadReceived}, WindowClipboard_Primary);
        } else {
            copy_range Range = SelectionCopyRange(&App->Screen);
            if (PublishCopy(App, Connection->Payload, Connection->PayloadReceived) && !memcmp(&Range, Connection->Request->Data, sizeof(Range)))
                ConfirmCopy(App, Connection->PayloadReceived);
        }
    } break;

    case RequestForegroundPid: {
        if (Status != StatusOk || Connection->PayloadReceived != sizeof(uint32_t))
            break;

        uint32_t Pid = *(uint32_t*)Connection->Payload;

        char Text[16];
        int Size = snprintf(Text, sizeof(Text), "%u", Pid);
        PublishCopy(App, (uint8_t*)Text, (uint32_t)Size);
    } break;

    case RequestPalette: {
        if (Status != StatusOk || Connection->PayloadReceived != PALETTE_PAYLOAD_SIZE)
            break;

        uint32_t Theme = *(uint32_t*)Connection->Payload;
        uint8_t* Data = Connection->Payload + sizeof(Theme);
        if (Theme >= COUNT(ThemeNames) || !ThemeValid(Data, THEME_SIZE)) {
            ConnectionLost(App);
            return false;
        }

        SetPalette(App, Theme, Data);
        settings_picker* Picker = &App->SettingsPicker;
        if ((Picker->Flags & SETTINGS_PICKER_OPEN) && Picker->Page == SETTINGS_PAGE_THEME)
            SET_FLAG(Picker->Flags, SETTINGS_PICKER_MISSING, Picker->Choice != Theme);
    } break;

    case RequestResize: {
        App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
    } break;

    case RequestCreateSession: {
        W->Flags &= ~(SESSION_CREATE_WANTED);

        if (Status == StatusOk) {
            W->SessionId = (uint32_t)Connection->Response.SessionId;
            W->Flags = SESSION_SYNCING;
            ResetView(App);
        }

        App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
    } break;

    case RequestSelectSession: {
        if (Connection->Request->SessionId == W->SessionId) {
            W->Flags &= ~(SESSION_SELECT_PENDING);

            if (Status == StatusExited)
                W->SessionId = 0;
        }

        App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
    } break;

    case RequestKillSession: {
        App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
    } break;

    default: {
    } break;
    }

    return true;
}

static bool
ProgressFrontendConnection(frontend* App, bool UpdateView)
{
    connection* Connection = &App->Connection;
    bool Pending = ((Connection->Flags & CONNECTION_PENDING) != 0);
    if (!ProgressRequest(Connection)) {
        ConnectionLost(App);
        return false;
    }

    if (UpdateView && ((Connection->Flags & CONNECTION_SNAPSHOT_READY) != 0)) {
        session_state* W = &App->SessionState;
        W->SnapshotAck = Connection->Snapshot->Generation;
        ApplySnapshot(App, Connection->Snapshot);
        W->ObservedScroll = App->Screen.Scroll;
        Connection->Flags &= ~(CONNECTION_SNAPSHOT_READY);
    }

    if (Pending && !(Connection->Flags & CONNECTION_PENDING))
        return CompleteFrontendRequest(App);

    return true;
}

static bool
CanUpdateView(frontend* App)
{
    return !(App->Renderer.Flags & (RENDERER_LIVE_RESIZE | RENDERER_RESIZE_PENDING));
}

static uint64_t
RequestDeadline(frontend* App, uint64_t Now)
{
    connection* Connection = &App->Connection;
    if (!CanUpdateView(App))
        return Connection->KeepaliveAt;

    if ((App->SessionState.Flags & SESSION_SUBSCRIPTION_WANTED) || App->SessionState.SnapshotAck ||
        !(Connection->Flags & CONNECTION_SUBSCRIBED) || (Connection->Flags & CONNECTION_SNAPSHOT_READY))
        return Now;

    uint32_t Search = App->Search.Flags;
    if (Search & (SEARCH_BEGIN_WANTED | SEARCH_END_WANTED))
        return Now;

    if ((Search & SEARCH_READY) && ((Search & SEARCH_OVERVIEW_WANTED) || ((Search & SEARCH_WANTED) && App->Screen.CellCols)))
        return Now;

    if (App->Input.End != App->Input.Begin)
        return MinU64(Connection->KeepaliveAt, App->Input.RetryAt);

    return Connection->KeepaliveAt;
}

static void
Read(frontend* App)
{
    if (!ConnectStep(App))
        return;

    session_state* W = &App->SessionState;
    bool UpdateView = CanUpdateView(App);
    if (UpdateView && W->ObservedScroll != App->Screen.Scroll) {
        W->ObservedScroll = App->Screen.Scroll;
        W->Flags |= SESSION_SUBSCRIPTION_WANTED;
    }

    if (!ProgressFrontendConnection(App, UpdateView))
        return;

    connection* Connection = &App->Connection;
    if (((Connection->Flags & CONNECTION_PENDING) != 0) || ((App->Flags & APP_QUIT) != 0))
        return;

    uint64_t Now = GetMonoTimeMicros();
    if (!UpdateView && Now < Connection->KeepaliveAt)
        return;

    term_command_buffer* Cmd = &Connection->Outgoing;

    input* Input = &App->Input;
    input_segment* Segment = Input->SegmentBegin != Input->SegmentEnd
                                      ? Input->Segments + Input->SegmentBegin % INPUT_SEGMENT_CAPACITY
                                      : nullptr;

    bool SendInput = Segment && Now >= App->Input.RetryAt &&
                     (Segment->SessionId != W->SessionId || (!(W->Flags & SESSION_SELECT_PENDING) && !(W->Flags & SESSION_RESIZE_WANTED) && !(W->Flags & SESSION_CREATE_WANTED)));

    if (!UpdateView) {
        TermPushRequest(Cmd, RequestKeepalive, W->SessionId);
    } else if (W->SnapshotAck) {
        request* Request = TermPushRequest(Cmd, RequestAckSnapshot, W->SessionId);
        Request->Size = sizeof(W->SnapshotAck);
        *(uint64_t*)Request->Data = W->SnapshotAck;
        W->SnapshotAck = 0;
    } else if (Connection->Flags & CONNECTION_PALETTE_WANTED) {
        TermPushRequest(Cmd, RequestPalette, W->SessionId);
        Connection->Flags &= ~CONNECTION_PALETTE_WANTED;
    } else if (App->Search.Flags & SEARCH_END_WANTED) {
        TermPushRequest(Cmd, RequestSearchEnd, W->SessionId);
        App->Search.Flags &= ~(SEARCH_END_WANTED);
    } else if (App->Search.Flags & SEARCH_BEGIN_WANTED) {
        TermPushRequest(Cmd, RequestSearchBegin, W->SessionId);
        App->Search.Flags &= ~(SEARCH_BEGIN_WANTED);
    } else if (((App->Search.Flags & SEARCH_READY) != 0) && ((App->Search.Flags & SEARCH_WANTED) != 0) && App->Screen.CellCols) {
        frontend_search* Search = &App->Search;
        request* Request = TermPushRequest(Cmd, RequestSearch, W->SessionId);
        search_query Query{Search->Start, Search->Scanned, ((Search->Flags & SEARCH_BACKWARD) != 0) ? 1u : 0u, Search->OverviewRevision};
        Request->Size = sizeof(Query) + Search->Size;
        memcpy(Request->Data, &Query, sizeof(Query));
        memcpy(Request->Data + sizeof(Query), Search->Text, Search->Size);
        Search->Flags &= ~(SEARCH_WANTED);
        Search->RequestRevision = Search->Revision;
    } else if (App->Clipboard.Flags & CLIPBOARD_WANTED) {
        request* Request = TermPushRequest(Cmd, RequestCopySelection, App->Clipboard.SessionId);
        Request->Size = sizeof(App->Clipboard.Range);
        memcpy(Request->Data, &App->Clipboard.Range, sizeof(App->Clipboard.Range));
        SET_FLAG(App->Clipboard.Flags, CLIPBOARD_PRIMARY_REQUESTED, (App->Clipboard.Flags & CLIPBOARD_PRIMARY_WANTED) != 0);
        App->Clipboard.Flags &= ~(CLIPBOARD_WANTED | CLIPBOARD_PRIMARY_WANTED);
    } else if (App->Clipboard.Flags & CLIPBOARD_PID_WANTED) {
        TermPushRequest(Cmd, RequestForegroundPid, App->Clipboard.PidSessionId);
        App->Clipboard.Flags &= ~(CLIPBOARD_PID_WANTED);
    } else if (!(W->Flags & (SESSION_CREATE_WANTED | SESSION_SELECT_PENDING)) &&
               (!(W->Flags & SESSION_RESIZE_WANTED) || !W->SessionId) &&
               (((W->Flags & SESSION_SUBSCRIPTION_WANTED) != 0) || !(Connection->Flags & CONNECTION_SUBSCRIBED))) {
        request* Request = TermPushRequest(Cmd, RequestSubscribe, W->SessionId);
        Request->Rows = App->Screen.Rows;
        Request->ScrollOffset = App->Screen.Scroll;
        snapshot_subscription Subscription{App->Renderer.FrameInterval, view_anchor{App->Screen.HistorySequence, App->Screen.HistoryEpoch}};
        Request->Size = sizeof(Subscription);
        memcpy(Request->Data, &Subscription, sizeof(Subscription));
        W->Flags &= ~(SESSION_SUBSCRIPTION_WANTED);
    } else if (((App->Search.Flags & SEARCH_READY) != 0) && ((App->Search.Flags & SEARCH_OVERVIEW_WANTED) != 0)) {
        frontend_search* Search = &App->Search;
        request* Request = TermPushRequest(Cmd, RequestSearchOverview, W->SessionId);
        Request->Size = sizeof(Search->OverviewScanned) + Search->Size;
        *(uint32_t*)Request->Data = Search->OverviewScanned;
        memcpy(Request->Data + sizeof(Search->OverviewScanned), Search->Text, Search->Size);
        Search->Flags &= ~(SEARCH_OVERVIEW_WANTED);
        Search->OverviewRequestRevision = Search->OverviewRevision;
    } else if (SendInput) {
        request* Request = TermPushRequest(Cmd, RequestInput, Segment->SessionId);
        Input->RequestEpoch = Input->Epoch;
        Request->Size = MinU32(INPUT_CAPACITY, Segment->Size);
        Request->Cols = Segment->Cols;
        Request->Rows = Segment->Rows;
        memcpy(Request->Data, Input->Pending + Input->Begin, Request->Size);
    } else if (W->KillWanted) {
        TermPushRequest(Cmd, RequestKillSession, W->KillWanted);
        W->KillWanted = 0;
    } else if (W->Flags & SESSION_CREATE_WANTED) {
        request* Request = TermPushRequest(Cmd, RequestCreateSession, W->SessionId);
        Request->Cols = App->Screen.Cols;
        Request->Rows = App->Screen.Rows;
    } else if (W->Flags & SESSION_SELECT_PENDING) {
        TermPushRequest(Cmd, RequestSelectSession, W->SessionId);
    } else if (((W->Flags & SESSION_RESIZE_WANTED) != 0) && W->SessionId) {
        request* Request = TermPushRequest(Cmd, RequestResize, W->SessionId);
        Request->Cols = App->Screen.Cols;
        Request->Rows = App->Screen.Rows;
        W->Flags &= ~(SESSION_RESIZE_WANTED);
    } else if (Now >= Connection->KeepaliveAt) {
        TermPushRequest(Cmd, RequestKeepalive, W->SessionId);
    } else {
        return;
    }

    bool Began = SubmitRequest(Connection, Cmd);
    DASSERT(Began);
    Connection->KeepaliveAt = Now + KEEPALIVE_INTERVAL_US;

    ProgressFrontendConnection(App, UpdateView);
}
