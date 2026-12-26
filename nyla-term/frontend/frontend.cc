static frontend*
AllocFrontend(alloc* Alloc)
{
    frontend* App = PUSH_ALLOC(Alloc, frontend, 1);
    App->Renderer.Fonts[FONT_ZOOM_NORMAL] = PUSH_ALLOC(Alloc, text_font, 1);
    App->Renderer.Font = App->Renderer.Fonts[FONT_ZOOM_NORMAL];
    App->Screen.Title = PUSH_ALLOC(Alloc, uint8_t, TITLE_CAPACITY);
    App->Screen.Wrapped = PUSH_ALLOC(Alloc, uint8_t, MAX_ROWS + 1);
    App->Input.Segments = PUSH_ALLOC(Alloc, input_segment, INPUT_SEGMENT_CAPACITY);
    App->Input.Pending = PUSH_ALLOC_UNINITIALIZED(Alloc, uint8_t, INPUT_QUEUE_CAPACITY);
    App->Clipboard.Data = PUSH_ALLOC_UNINITIALIZED(Alloc, uint8_t, MAX_COPY_SIZE);
    App->Clipboard.PasteBytes = PUSH_ALLOC_UNINITIALIZED(Alloc, uint8_t, INPUT_QUEUE_CAPACITY);
    App->BackendPicker.Store = PUSH_ALLOC(Alloc, profile_store, 1);
    App->BackendPicker.Name = PUSH_ALLOC(Alloc, char, PROFILE_NAME_CAPACITY);
    App->BackendPicker.Error = PUSH_ALLOC(Alloc, char, PICKER_ERROR_CAPACITY);
    App->BackendPicker.Items = PUSH_ALLOC(Alloc, backend_profile, PROFILE_CAPACITY);
    App->SessionState.Sessions = PUSH_ALLOC(Alloc, session_info, MAX_SESSIONS);
    App->Status.Text = PUSH_ALLOC_UNINITIALIZED(Alloc, char, STATUS_CAPACITY);
    App->Search.Positions = PUSH_ALLOC(Alloc, uint64_t, SEARCH_CAPACITY + 1);
    App->Search.Text = PUSH_ALLOC(Alloc, uint8_t, SEARCH_CAPACITY);

    return App;
}

static void
UserInit()
{
    std_args Args = ParseStdArgs();
    if (!Args.Count)
        exit(1);

    startup_result StartupState{};
    int Result = Startup(&StartupState, Args.Count, Args.Values);
    if (Result)
        exit(Result < 0 ? 0 : Result);

    Frontend = AllocFrontend(&PermanentAlloc);
    InitSessionState(Frontend, &StartupState);
}

static void
WaitEvents(frontend* App, uint64_t Now, uint64_t Deadline)
{
    connection* Connection = &App->Connection;
    bool Writing = RequestWriting(Connection);
    if (Writing && TransportWriteReady(&Connection->Transport))
        return;

    window_wait_source Source{ConnectionFd(Connection), !Writing, Writing};
    WinWaitEvents(Now, Deadline, ConnectionConnected(Connection) ? &Source : nullptr);
}

static uint64_t
ScrollSelection(frontend* App, uint64_t Now)
{
    viewport* S = &App->Screen;
    input* Input = &App->Input;
    if (!(S->Flags & VIEW_SELECTING) || !AcceptInput(App) || (S->Flags & VIEW_IN_ALT_SCREEN) ||
        (App->Renderer.Flags & RENDERER_HIDDEN)) {
        Input->SelectionScrollAt = 0;
        return UINT64_MAX;
    }

    int32_t Height = App->Renderer.Font->CellHeight;
    int32_t Top = ContentTop(App);
    int32_t Bottom = Top + S->Rows * Height;
    int32_t Rows = 0;
    if (Input->SelectionY < Top + Height) {
        Rows = MinI32(8, 1 + (Top + Height - 1 - Input->SelectionY) / Height);
    } else if (Input->SelectionY >= Bottom - Height) {
        Rows = -MinI32(8, 1 + (Input->SelectionY - Bottom + Height) / Height);
    }

    if (!Rows || (Rows > 0 && S->Scroll == S->HistoryRows) || (Rows < 0 && !S->Scroll)) {
        Input->SelectionScrollAt = 0;
        return UINT64_MAX;
    }

    if (!Input->SelectionScrollAt)
        return UINT64_MAX;

    if (Now >= Input->SelectionScrollAt) {
        SetScrollPosition(App, (double)S->Scroll + Rows);
        Input->Flags |= INPUT_SELECTION_SCROLLED;
        Input->ClickAt = 0;
        Input->SelectionScrollAt = Now + SELECTION_SCROLL_US;
    }

    return Input->SelectionScrollAt;
}

static void
UpdateTitle(frontend* App)
{
    viewport* Screen = &App->Screen;
    if (!(Screen->Flags & VIEW_TITLE_DIRTY))
        return;

    Screen->Flags &= ~(VIEW_TITLE_DIRTY);
    byteview Title{Screen->Title, Screen->TitleSize};
    if (Title.Size)
        WinSetTitle(Title);
}

static void
Pump(frontend* App)
{
    PollEvents(App);
    if (App->Flags & APP_QUIT)
        return;

    Read(App);
    UpdateTitle(App);
}

static uint64_t
Update(frontend* App)
{
    frontend_renderer* Renderer = &App->Renderer;
    uint64_t UpdateStart = GetMonoTimeMicros();
    uint64_t Interval = RhiGetTiming().RefreshNs / 1000;
    DASSERT(Interval);

    if (Renderer->FrameInterval != Interval) {
        Renderer->FrameInterval = Interval;
        Renderer->NextFrame = MinU64(Renderer->NextFrame, UpdateStart + Interval);
        App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
    }

    Pump(App);

    if (App->Flags & APP_QUIT)
        return GetMonoTimeMicros();

    uint64_t Now = GetMonoTimeMicros();
    uint64_t SelectionDeadline = ScrollSelection(App, Now);
    if (FrameDeadline(App, Now) <= Now) {
        Renderer->NextFrame = Now + Interval;
        Frame(App, nullptr, !(Renderer->Flags & RENDERER_DIRTY), UpdateStart);
        RhiSampleVsync(VSYNC_SAMPLE_US);
    }

    uint64_t Deadline = MinU64(FrameDeadline(App, GetMonoTimeMicros()), SelectionDeadline);

    if (!ConnectionConnected(&App->Connection)) {
        if (App->SessionState.ConnectUntil)
            Deadline = MinU64(Deadline, App->SessionState.ConnectAt);
    } else if (!(App->Connection.Flags & CONNECTION_PENDING)) {
        Deadline = MinU64(Deadline, RequestDeadline(App, Now));
    }

    return Deadline;
}

static void
UserMain()
{
    window_config Config{"nyla-term", 1100, 720, false, false};
    WinConfigure(&Config);

    frontend* App = Frontend;
    Init(App);
    PlatformInit(App);
    bool Shown = false;
    App->Renderer.Flags |= RENDERER_DIRTY;

    while (!(App->Flags & APP_QUIT)) {
        uint64_t Deadline = Update(App);

        if (App->Flags & APP_QUIT)
            break;

        if (!Shown) {
            WinShow();
            Shown = true;
        }

        App->Renderer.WakeAt = Deadline;
        WaitEvents(App, GetMonoTimeMicros(), Deadline);
    }

}
