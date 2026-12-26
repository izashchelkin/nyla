#define MENU_HEIGHT 310
#define MENU_HEADER 42.0f
#define MENU_ROW 28.0f
#define MENU_PADDING 16.0f

static void
MenuDraw(ui_context* Ui, menu_view* Menu, float Width, uint32_t Tint)
{
    ui_style* Style = &Ui->Style;
    float Line = UiGetTextLineHeight(Ui);
    float Height = (float)MENU_HEIGHT;

    UiRect(Ui, ui_rect{0, 0, Width, Height}, Style->Panel);
    UiRectGloss(Ui, ui_rect{0, 0, Width, MENU_HEADER}, Tint, 0, false);
    UiRect(Ui, ui_rect{0, Height - 1, Width, 1}, Style->PanelBorder);

    const char* Prompt = "run";
    float TextY = UiSnap((MENU_HEADER - Line) * 0.5f, Ui->Scale, Ui->Origin.y);
    UiText(Ui, MENU_PADDING, TextY, 1, Style->TitleText, Prompt);

    float BoxX = MENU_PADDING * 2 + UiTextWidth(Ui, Prompt, (uint32_t)strlen(Prompt));
    ui_rect Box{BoxX, 8, MAX(Width - BoxX - MENU_PADDING, 1.0f), MENU_HEADER - 16};
    UiRectRounded(Ui, Box, Style->Frame, Style->FrameRounding);
    UiRectStroked(Ui, Box, Style->Border, Style->FrameRounding, Style->FrameBorderSize);

    ui_rect Inside{Box.X + Style->FramePaddingX, Box.Y, MAX(Box.W - Style->FramePaddingX * 2, 1.0f), Box.H};
    float CursorX = UiTextWidth(Ui, Menu->Query, Menu->Cursor);
    float Shift = MAX(CursorX + 1 - Inside.W, 0.0f);
    UiPushClipRect(Ui, Inside);
    UiText(Ui, Inside.X - Shift, TextY, 1, Style->Text, Menu->Query);
    UiRect(Ui, ui_rect{Inside.X - Shift + CursorX, TextY, 1, Line}, Style->Text);
    UiPopClipRect(Ui);

    UiPushClipRect(Ui, ui_rect{0, 0, Width - MENU_PADDING, Height});
    float RowsY = MENU_HEADER + 6;
    for (uint32_t i = 0; i < Menu->Rows; ++i) {
        ui_rect Row{MENU_PADDING * 0.5f, RowsY + (float)i * MENU_ROW, Width - MENU_PADDING * 1.5f, MENU_ROW};
        bool Selected = i == Menu->Selected;
        if (Selected)
            UiRectGloss(Ui, Row, Style->Highlight, Style->FrameRounding, false);

        float RowY = UiSnap(Row.Y + (MENU_ROW - Line) * 0.5f, Ui->Scale, Ui->Origin.y);
        UiText(Ui, MENU_PADDING, RowY, 1, Selected ? Style->HighlightText : Style->Text, Menu->Names[i]);
    }

    if (!Menu->Rows && !Menu->Scanning)
        UiText(Ui, MENU_PADDING, RowsY + 4, 1, Style->TextDisabled, "No matches");

    if (!Menu->Scanning)
        UiTextf(Ui, MENU_PADDING, Height - Line - 10, 1, Style->TextDisabled, "%u / %u", Menu->MatchCount, Menu->Count);

    UiPopClipRect(Ui);
}

static uint32_t
UiHexColor(uint32_t Rgb)
{
    return UiColor((Rgb >> 16) & 0xFF, (Rgb >> 8) & 0xFF, Rgb & 0xFF, 255);
}

static void
FrameDamageAdd(rect Rect)
{
    RectListAdd(Wm->FrameDamage, &Wm->FrameDamageCount, COUNT(Wm->FrameDamage),
                RectClip(Rect, Wm->LogicalWidth, Wm->LogicalHeight));
}

static void
FrameDamageBorder(rect Bounds)
{
    uint32_t Width = MIN((uint32_t)BORDER_WIDTH, MIN(Bounds.Width, Bounds.Height) / 2);
    uint32_t Side = Bounds.Height - 2 * Width;
    int32_t Inner = Bounds.Y + (int32_t)Width;

    FrameDamageAdd(rect{Bounds.X, Bounds.Y, Bounds.Width, Width});
    FrameDamageAdd(rect{Bounds.X, Bounds.Y + (int32_t)(Bounds.Height - Width), Bounds.Width, Width});
    FrameDamageAdd(rect{Bounds.X, Inner, Width, Side});
    FrameDamageAdd(rect{Bounds.X + (int32_t)(Bounds.Width - Width), Inner, Width, Side});
}

static void
SystemLoadRequest(system_load* Load)
{
    if (Load->Reading)
        return;

    for (uint32_t i = 0; i < SystemLoadFile_Count; ++i) {
        if (Load->Fds[i] < 0)
            continue;

        ++Load->Reading;
        io_uring_sqe* Entry = IoUringPush(IoUringEvent_SystemLoad, i, 0);
        Entry->opcode = IORING_OP_READ;
        Entry->flags  = IOSQE_ASYNC;
        Entry->fd     = Load->Fds[i];
        Entry->addr   = (uint64_t)Load->Texts[i];
        Entry->len    = SYSTEM_LOAD_TEXT - 1;
    }
}

static uint64_t
SystemLoadField(char* Text, const char* Key)
{
    char* At = strstr(Text, Key);
    if (!At)
        return 0;

    return strtoull(At + strlen(Key), nullptr, 10);
}

static void
SystemLoadInit(system_load* Load)
{
    *Load = system_load{};
    for (uint32_t i = 0; i < SystemLoadFile_Count; ++i)
        Load->Fds[i] = -1;

    Load->Fds[SystemLoadFile_Cpu]     = open("/sys/fs/cgroup/cpu.stat", O_RDONLY | O_CLOEXEC);
    Load->Fds[SystemLoadFile_Memory]  = open("/proc/meminfo", O_RDONLY | O_CLOEXEC);
    Load->Fds[SystemLoadFile_Network] = open("/proc/net/dev", O_RDONLY | O_CLOEXEC);
    Load->Cpus = (uint32_t)MaxI64(sysconf(_SC_NPROCESSORS_ONLN), 1L);

    const char* Pressures[SYSTEM_LOAD_PRESSURES] = {"/proc/pressure/cpu", "/proc/pressure/memory", "/proc/pressure/io"};
    for (uint32_t i = 0; i < SYSTEM_LOAD_PRESSURES; ++i)
        Load->Fds[SystemLoadFile_Pressures + i] = open(Pressures[i], O_RDONLY | O_CLOEXEC);

    DIR* Dir = opendir("/sys/block");
    if (!Dir)
        return;

    for (dirent* Entry = readdir(Dir); Entry && Load->DiskCount < SYSTEM_LOAD_DISKS; Entry = readdir(Dir)) {
        if (Entry->d_name[0] == '.')
            continue;

        char Path[sizeof(Entry->d_name) + 32];
        snprintf(Path, sizeof(Path), "/sys/block/%s/device", Entry->d_name);
        if (access(Path, F_OK) != 0)
            continue;

        snprintf(Path, sizeof(Path), "/sys/block/%s/stat", Entry->d_name);
        int Fd = open(Path, O_RDONLY | O_CLOEXEC);
        if (Fd >= 0)
            Load->Fds[SystemLoadFile_Disks + Load->DiskCount++] = Fd;
    }

    closedir(Dir);
}

static float
SystemLoadRateHeight(double BytesPerSecond, double Floor, double Ceiling)
{
    double Height = log2(1.0 + BytesPerSecond / Floor) / log2(1.0 + Ceiling / Floor);

    return (float)CLAMP(Height, 0.0, 1.0);
}

static float
SystemLoadPressureHeight(uint64_t Stalled, uint64_t Elapsed)
{
    double Floor = 0.001;
    double Ratio = MIN((double)Stalled / Elapsed, 1.0);

    return (float)(log2(1.0 + Ratio / Floor) / log2(1.0 + 1.0 / Floor));
}

static void
SystemLoadSample(system_load* Load)
{
    char* Text = Load->Texts[SystemLoadFile_Cpu];
    uint64_t Now = GetMonoTimeMicros();

    uint64_t User = 0, Nice = 0, System = 0;
    if (Text[0]) {
        User = SystemLoadField(Text, "user_usec ");
        Nice = SystemLoadField(Text, "nice_usec ");
        System = SystemLoadField(Text, "system_usec ");
    }

    uint64_t Read = 0, Written = 0;
    for (uint32_t i = 0; i < Load->DiskCount; ++i) {
        Text = Load->Texts[SystemLoadFile_Disks + i];
        if (!Text[0])
            continue;

        char* At = Text;
        uint64_t Fields[7];
        for (uint32_t k = 0; k < COUNT(Fields); ++k)
            Fields[k] = strtoull(At, &At, 10);

        Read += Fields[2] * 512;
        Written += Fields[6] * 512;
    }

    uint64_t Received = 0, Sent = 0;
    char* Next = Load->Texts[SystemLoadFile_Network];
    while (Next) {
        char* Line = strsep(&Next, "\n");
        char* At = strchr(Line, ':');
        if (!Next || !At)
            continue;

        Line += strspn(Line, " ");
        if (!strncmp(Line, "lo:", 3))
            continue;

        ++At;
        uint64_t Fields[9];
        for (uint32_t k = 0; k < COUNT(Fields); ++k)
            Fields[k] = strtoull(At, &At, 10);

        Received += Fields[0];
        Sent += Fields[8];
    }

    uint64_t Some[SYSTEM_LOAD_PRESSURES]{};
    uint64_t Full[SYSTEM_LOAD_PRESSURES]{};
    for (uint32_t i = 0; i < SYSTEM_LOAD_PRESSURES; ++i) {
        Text = Load->Texts[SystemLoadFile_Pressures + i];
        if (!Text[0])
            continue;

        Some[i] = SystemLoadField(Text, "total=");
        char* FullLine = strstr(Text, "full ");
        if (FullLine)
            Full[i] = SystemLoadField(FullLine, "total=");
    }

    float Used = 0, Cache = 0;
    Text = Load->Texts[SystemLoadFile_Memory];
    if (Text[0]) {
        double Total = (double)SystemLoadField(Text, "MemTotal:");
        double Free = (double)SystemLoadField(Text, "MemFree:");
        double Available = (double)SystemLoadField(Text, "MemAvailable:");
        if (Total > 0 && Available <= Total) {
            Used = (float)((Total - Available) / Total);
            Cache = (float)(MAX(Available - Free, 0.0) / Total);
        }
    }

    bool Primed = Load->Primed;
    uint64_t Elapsed = Now - Load->At;
    uint64_t DeltaUser = User - MIN(Load->User, User);
    uint64_t DeltaNice = Nice - MIN(Load->Nice, Nice);
    uint64_t DeltaSystem = System - MIN(Load->System, System);
    uint64_t DeltaRead = Read - MIN(Load->Read, Read);
    uint64_t DeltaWritten = Written - MIN(Load->Written, Written);
    uint64_t DeltaReceived = Received - MIN(Load->Received, Received);
    uint64_t DeltaSent = Sent - MIN(Load->Sent, Sent);
    uint64_t DeltaSome[SYSTEM_LOAD_PRESSURES]{};
    uint64_t DeltaFull[SYSTEM_LOAD_PRESSURES]{};
    for (uint32_t i = 0; i < SYSTEM_LOAD_PRESSURES; ++i) {
        DeltaSome[i] = Some[i] - MIN(Load->PressureSome[i], Some[i]);
        DeltaFull[i] = Full[i] - MIN(Load->PressureFull[i], Full[i]);
        Load->PressureSome[i] = Some[i];
        Load->PressureFull[i] = Full[i];
    }

    Load->Primed = true;
    Load->At = Now;
    Load->User = User;
    Load->Nice = Nice;
    Load->System = System;
    Load->Read = Read;
    Load->Written = Written;
    Load->Received = Received;
    Load->Sent = Sent;
    if (!Primed || !Elapsed)
        return;

    double Span = (double)Elapsed * Load->Cpus;
    float CpuNice = (float)MIN(DeltaNice / Span, 1.0);
    float CpuUser = (float)MIN((DeltaUser - MIN(DeltaNice, DeltaUser)) / Span, 1.0 - CpuNice);
    float CpuSystem = (float)MIN(DeltaSystem / Span, 1.0 - CpuNice - CpuUser);

    double Seconds = Elapsed / 1e6;
    float IoRead = SystemLoadRateHeight(DeltaRead / Seconds, 64 * 1024, 4.0 * 1024 * 1024 * 1024);
    float IoWrite = SystemLoadRateHeight(DeltaWritten / Seconds, 64 * 1024, 4.0 * 1024 * 1024 * 1024);
    float Download = SystemLoadRateHeight(DeltaReceived / Seconds, 1024, 1024 * 1024 * 1024);
    float Upload = SystemLoadRateHeight(DeltaSent / Seconds, 1024, 1024 * 1024 * 1024);

    float Pressure[SYSTEM_LOAD_PRESSURES * 2];
    for (uint32_t i = 0; i < SYSTEM_LOAD_PRESSURES; ++i) {
        Pressure[i * 2] = SystemLoadPressureHeight(DeltaSome[i], Elapsed);
        Pressure[i * 2 + 1] = SystemLoadPressureHeight(DeltaFull[i], Elapsed);
    }

    system_load_sample* Sample = &Load->Samples[Load->Head];
    Sample->A = float4{CpuUser, CpuNice, CpuSystem, Used};
    Sample->B = float4{Cache, IoRead, IoWrite, 0};
    Sample->C = float4{Pressure[0], Pressure[1], Pressure[2], Pressure[3]};
    Sample->D = float4{Pressure[4], Pressure[5], Download, Upload};
    Load->Head = (Load->Head + 1) % SYSTEM_LOAD_HISTORY;
    ++Load->Count;
}

static uint32_t
BarLcdOrder()
{
    int32_t Subpixel = ScreenSubpixel();

    return Subpixel == SCREEN_SUBPIXEL_HORIZONTAL_RGB   ? FONT_LCD_RGB
           : Subpixel == SCREEN_SUBPIXEL_HORIZONTAL_BGR ? FONT_LCD_BGR
                                                        : FONT_LCD_NONE;
}

static void
BarFontSelect(uint32_t Scale120, uint32_t LcdOrder)
{
    if (Wm->BarFont && Wm->BarFont->Scale120 == Scale120 && Wm->BarFont->LcdOrder == LcdOrder)
        return;

    ui_pack_font* Font = nullptr;
    for (uint32_t i = 0; i < Wm->BarFontCount && !Font; ++i) {
        if (Wm->BarFonts[i].Scale120 == Scale120 && Wm->BarFonts[i].LcdOrder == LcdOrder)
            Font = &Wm->BarFonts[i];
    }

    if (!Font && Wm->BarFontCount < BAR_FONT_SLOTS) {
        Font = &Wm->BarFonts[Wm->BarFontCount++];
        UiPackFontBuild(Font, &Wm->Scratch, Scale120, LcdOrder);
    }

    Wm->BarFont = Font;
    if (Font && Font->Text.Texture)
        UiRenderSetFont(&Wm->Ui, Font->Text.View, &Font->Font);
    else
        UiRenderSetFont(&Wm->Ui, nullptr, nullptr);
}

static void
BarFontUpload(rhi_cmdlist Cmd)
{
    if (Wm->BarFont)
        UiPackFontUpload(Wm->BarFont, Cmd);
}

static float3
StackAccent(uint32_t StackIndex, float Saturation, float Value)
{
    uint32_t Degrees = 180 + 180 * StackIndex / (STACK_COUNT - 1);

    return HsvToRgb((float)Degrees / 360.0f, Saturation, Value);
}

static uint32_t
BarTint(uint32_t StackIndex)
{
    float3 Accent = StackAccent(StackIndex, 1.0f, 220.0f / 255.0f);
    float Channels[3] = {Accent.x, Accent.y, Accent.z};

    uint32_t Color = 0;
    for (uint32_t i = 0; i < 3; ++i) {
        uint32_t Shift = 16 - 8 * i;
        int32_t Dark = (int32_t)((BAR_COLOR >> Shift) & 0xFF);
        int32_t Light = (int32_t)(CLAMP(Channels[i], 0.0f, 1.0f) * 255.0f + 0.5f);
        Color |= (uint32_t)(Dark + (Light - Dark) / 3) << Shift;
    }

    return Color;
}

static uint32_t
OverviewTint(uint32_t StackIndex)
{
    float3 Accent = StackAccent(StackIndex, 0.65f, 1.0f);

    return (uint32_t)(Accent.x * 255.0f + 0.5f) << 16 | (uint32_t)(Accent.y * 255.0f + 0.5f) << 8 | (uint32_t)(Accent.z * 255.0f + 0.5f);
}

static void
OverviewDraw(ui_context* Ui, overview_view* View)
{
    float LineHeight = UiGetTextLineHeight(Ui);

    for (uint32_t i = 0; i < MAX_CLIENTS; ++i) {
        rect Thumb = View->Thumbs[i];
        if (RectEmpty(Thumb))
            continue;

        uint32_t Tint = UiHexColor(OverviewTint(View->Stacks[i]));
        ui_rect Frame{(float)Thumb.X - OVERVIEW_BORDER, (float)Thumb.Y - OVERVIEW_BORDER,
                      (float)Thumb.Width + 2 * OVERVIEW_BORDER, (float)Thumb.Height + 2 * OVERVIEW_BORDER};
        UiFrame(Ui, Frame, OVERVIEW_BORDER, Tint);

        char Digit[2]{(char)('1' + View->Stacks[i]), 0};
        UiRect(Ui, ui_rect{Frame.X, Frame.Y, UiTextWidth(Ui, Digit, 1) + 10, LineHeight + 4}, Tint);
        UiText(Ui, Frame.X + 5, Frame.Y + 2, 1, UiHexColor(BAR_COLOR), Digit);

        if (i + 1 == View->Selected) {
            ui_rect Selection{Frame.X - OVERVIEW_SELECTION, Frame.Y - OVERVIEW_SELECTION,
                              Frame.W + 2 * OVERVIEW_SELECTION, Frame.H + 2 * OVERVIEW_SELECTION};
            UiFrame(Ui, Selection, OVERVIEW_SELECTION, UiHexColor(View->Follow ? COLOR_ACTIVE_FOLLOW : 0xFFFFFF));
        }
    }
}

static void
RenderUploadSystemLoad(rhi_cmdlist Cmd)
{
    system_load* Load = &Wm->SystemLoad;
    if (Load->Count == Wm->SystemLoadUploaded)
        return;

    uint64_t First = Wm->SystemLoadUploaded > Load->Count ? 0 : Wm->SystemLoadUploaded;
    First = MAX(First, Load->Count - MIN(Load->Count, (uint64_t)SYSTEM_LOAD_HISTORY));

    system_load_sample* Samples = (system_load_sample*)RhiMapBuffer(Wm->SystemLoadSamples);
    for (uint64_t i = First; i < Load->Count; ++i) {
        uint32_t Slot = (uint32_t)(i % SYSTEM_LOAD_HISTORY);
        Samples[Slot] = Load->Samples[Slot];
        RhiBufferMarkWritten(Wm->SystemLoadSamples, Slot * (uint32_t)sizeof(system_load_sample), (uint32_t)sizeof(system_load_sample));
    }

    RhiUnmapBuffer(Wm->SystemLoadSamples);
    RhiCmdTransitionBuffer(Cmd, Wm->SystemLoadSamples, BufferState_Vertex);
    Wm->SystemLoadUploaded = Load->Count;
}

static void
RenderDrawSystemLoad(rhi_cmdlist Cmd)
{
    if (!Wm->SystemLoadShown)
        return;

    rhi_rect Scissor{0, 0, Wm->Screen.Width, Wm->Screen.Height};
    RhiCmdSetScissor(Cmd, &Scissor);
    RhiCmdBindGraphicsPipeline(Cmd, Wm->SystemLoadPipeline);
    RhiSetDrawConstant(Cmd, BYTEVIEW(&Wm->SystemLoadDraw));

    uint64_t Offset = 0;
    RhiCmdBindVertexBuffers(&Wm->Scratch, Cmd, 0, &Wm->SystemLoadSamples, 1, &Offset);
    RhiCmdDraw(Cmd, (SYSTEM_LOAD_GRAPHS + SYSTEM_LOAD_PRESSURES) * 6, SYSTEM_LOAD_HISTORY, 0, 0);
}

static void
RenderBuildUi()
{
    ui_context* Ui = &Wm->Ui;
    layout* Layout = &Wm->Layout;
    client_stack* Stack = LayoutActiveStack(Layout);

    BarFontSelect(ScreenScale(&Wm->Screen), BarLcdOrder());
    UiBeginFrame(Ui, Wm->Screen.Width, Wm->Screen.Height, (float)ScreenScale(&Wm->Screen) / 120, float2{});

    bool Locked = Wm->Lock.Serial != 0;
    overview_view Overview;
    OverviewBuildView(&Overview);
    if (Overview.Open)
        OverviewDraw(Ui, &Overview);

    if (memcmp(&Overview, &Wm->UiShownOverview, sizeof(Overview))) {
        FrameDamageAdd(rect{0, 0, Wm->LogicalWidth, Wm->LogicalHeight});
        Wm->UiShownOverview = Overview;
    }

    uint32_t Border = Locked || Overview.Open ? COLOR_NONE : LayoutBorderColor(Layout);
    rect Bounds{};
    if (Border != COLOR_NONE && Stack->ActiveClient) {
        Bounds = LayoutClient(Layout, Stack->ActiveClient)->Bounds;
        UiFrame(Ui, ui_rect{(float)Bounds.X, (float)Bounds.Y, (float)Bounds.Width, (float)Bounds.Height},
                (float)BORDER_WIDTH, UiHexColor(Border));
    }

    uint32_t TextColor = 0xC8C8C8;
    float TextPadding = 4;
    bool HideBar = Locked || ((Stack->Flags & STACK_FLAG_ZOOM) && Stack->ActiveClient && !Overview.Open);
    uint32_t Background = Layout->Follow ? COLOR_ACTIVE_FOLLOW : BarTint(Layout->ActiveStackIndex);
    uint32_t Group = Keyboard->Group;
    char Line[256]{};
    Wm->SystemLoadShown = false;

    if (!HideBar) {
        float Scale = (float)ScreenScale(&Wm->Screen) / 120;
        float Width = (float)Wm->LogicalWidth;
        float Height = (float)Layout->BarHeight;
        float Row = floorf(Height * 0.5f);
        float LineHeight = UiGetTextLineHeight(Ui);
        float TextY = floorf((Height - LineHeight) * 0.5f * Scale) / Scale;
        float TopY = floorf((Row - LineHeight) * 0.5f * Scale) / Scale;
        float BottomY = Row + floorf((Height - Row - LineHeight) * 0.5f * Scale) / Scale;
        bool German = Group == 1;
        const char* Language = German ? "DE" : "EN";
        float LanguageX = Width - UiTextWidth(Ui, Language, 2) - TextPadding * 2;
        float Gap = 4;
        float Padding = 5;
        float Available = LanguageX - Width * 0.5f - (SYSTEM_LOAD_GRAPHS + 1) * Gap;
        float ColumnWidth = Available >= SYSTEM_LOAD_GRAPHS * SYSTEM_LOAD_HISTORY * 2 ? 2 : 1;
        float GraphWidth = SYSTEM_LOAD_HISTORY * ColumnWidth;
        float RightX = LanguageX - SYSTEM_LOAD_GRAPHS * (GraphWidth + Gap) - Gap;
        bool Graphs = RightX >= Width * 0.5f;
        if (!Graphs)
            RightX = LanguageX;

        UiRectGloss(Ui, ui_rect{0, 0, RightX, Row}, UiHexColor(Background), 0, false);
        UiRectGloss(Ui, ui_rect{0, Row, RightX, Height - Row}, UiHexColor(BAR_TITLE_COLOR), 0, false);
        UiRect(Ui, ui_rect{0, Row - 1, RightX, 1}, UiHexColor(BAR_COLOR));
        UiRect(Ui, ui_rect{RightX, 0, LanguageX - RightX, Height}, UiHexColor(BAR_COLOR));
        UiRect(Ui, ui_rect{LanguageX, 0, Width - LanguageX, Height}, UiHexColor(German ? 0xFFFFFF : BAR_COLOR));
        UiText(Ui, LanguageX + TextPadding, TextY, 1, UiHexColor(German ? BAR_COLOR : TextColor), Language);

        char Title[MAX_TITLE]{};
        if (Stack->ActiveClient)
            snprintf(Title, sizeof(Title), "%s", ClientFromId(Stack->ActiveClient)->Title);

        wall_clock_time Now = GetWallTime();
        char Clock[32]{};
        snprintf(Clock, sizeof(Clock), "%02u:%02u:%02u  %02u.%02u.%04u", Now.Hour, Now.Minute, Now.Second, Now.Day,
                 Now.Month, Now.Year);

        uint32_t TopText = UiHexColor(Layout->Follow ? BAR_COLOR : 0xFFFFFF);
        uint32_t EmptyText = UiMix(TopText, UiHexColor(Background), 0.5f);
        float BoxWidth = floorf(UiTextWidth(Ui, "0", 1) + 10);
        float BoxX = TextPadding * 4 + UiTextWidth(Ui, Clock, (uint32_t)strlen(Clock));
        uint32_t Used = 0;

        UiPushClipRect(Ui, ui_rect{0, 0, RightX - TextPadding, Height});
        UiText(Ui, TextPadding * 2, TopY, 1, TopText, Clock);

        for (uint32_t i = 0; i < STACK_COUNT; ++i) {
            bool Active = i == Layout->ActiveStackIndex;
            if (Layout->Stacks[i].ClientsCount)
                Used |= 1u << i;

            ui_rect Box{BoxX + i * (BoxWidth + 3), 3, BoxWidth, Row - 7};
            UiGlossButton(Ui, Box, UiHexColor(Active ? 0xFFFFFF : Background), 3, Active);

            char Digit[2]{(char)('1' + i), 0};
            uint32_t DigitColor = Active ? UiHexColor(BAR_COLOR) : ((Used >> i) & 1 ? TopText : EmptyText);
            UiText(Ui, Box.X + floorf((BoxWidth - UiTextWidth(Ui, Digit, 1)) * 0.5f), TopY - 1, 1, DigitColor, Digit);
        }

        UiText(Ui, TextPadding * 2, BottomY, 1, UiHexColor(BAR_COLOR), Title);
        UiPopClipRect(Ui);

        snprintf(Line, sizeof(Line), "%s %u %x %s", Clock, (uint32_t)Layout->ActiveStackIndex, Used, Title);

        if (Graphs) {
            Wm->SystemLoadShown = true;
            Wm->SystemLoadDraw = system_load_draw{
                .OutputSize = float2{(float)Wm->Screen.Width, (float)Wm->Screen.Height},
                .Origin = float2{RightX + Gap, Padding},
                .Scale = Scale,
                .ColumnWidth = ColumnWidth,
                .Gap = Gap,
                .PressureHeight = 8,
                .PressureGap = 2,
                .Height = Height - Padding * 2,
                .Head = Wm->SystemLoad.Head,
            };
        }
    }

    menu_view Menu;
    MenuBuildView(&Wm->Menu, &Menu);
    if (Menu.Open && !Locked) {
        MenuDraw(Ui, &Menu, (float)Wm->LogicalWidth, UiHexColor(Background));
        Wm->SystemLoadShown = false;
    }

    UiEndFrame(Ui);

    if (memcmp(&Menu, &Wm->UiShownMenu, sizeof(Menu)) || (Menu.Open && Background != Wm->UiShownBackground)) {
        FrameDamageAdd(rect{0, 0, Wm->LogicalWidth, MENU_HEIGHT});
        Wm->UiShownMenu = Menu;
    }

    bool Changed = !HideBar && (Group != Wm->UiShownGroup || Wm->SystemLoad.Count != Wm->UiShownSystemLoad);
    if (Changed || !HideBar != Wm->UiShownBar || Background != Wm->UiShownBackground ||
        strcmp(Line, Wm->UiShownLine)) {
        FrameDamageAdd(rect{0, 0, Wm->LogicalWidth, Layout->BarHeight});
        Wm->UiShownBar = !HideBar;
        Wm->UiShownBackground = Background;
        Wm->UiShownGroup = Group;
        Wm->UiShownSystemLoad = Wm->SystemLoad.Count;
        memcpy(Wm->UiShownLine, Line, sizeof(Line));
    }

    if (memcmp(&Bounds, &Wm->UiShownBorder, sizeof(rect)) || Border != Wm->UiShownBorderColor) {
        FrameDamageBorder(Wm->UiShownBorder);
        FrameDamageBorder(Bounds);
        Wm->UiShownBorder = Bounds;
        Wm->UiShownBorderColor = Border;
    }
}
