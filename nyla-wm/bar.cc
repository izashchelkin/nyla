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
    RectListAdd(App->FrameDamage, &App->FrameDamageCount, COUNT(App->FrameDamage),
                RectClip(Rect, App->LogicalWidth, App->LogicalHeight));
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

static const char* SystemLoadNames[SystemLoad_Count] = {
    "cpu.user", "cpu.nice", "cpu.system", "mem.used", "mem.cache",
    "pressure.cpu.some", "pressure.cpu.full", "pressure.memory.some", "pressure.memory.full", "pressure.io.some", "pressure.io.full",
    "battery.charge", "battery.charging", "battery.discharging",
    "disk.read", "disk.written", "net.received", "net.sent",
};

static void
SystemLoadInit(system_load* Load)
{
    *Load = system_load{};

    char Directory[METRICS_PATH_CAPACITY];
    if (!MetricsStateDirectory(Directory, sizeof(Directory)))
        return;

    snprintf(Load->Path, sizeof(Load->Path), "%s/" SYSTEM_LOAD_APP METRICS_RING_SUFFIX, Directory);
}

static float
SystemLoadRateHeight(double BytesPerSecond, double Floor, double Ceiling)
{
    double Height = log2(1.0 + BytesPerSecond / Floor) / log2(1.0 + Ceiling / Floor);

    return (float)CLAMP(Height, 0.0, 1.0);
}

static float
SystemLoadPressureHeight(double Ratio)
{
    double Floor = 0.001;

    return (float)(log2(1.0 + Ratio / Floor) / log2(1.0 + 1.0 / Floor));
}

static void
SystemLoadSample(system_load* Load)
{
    double Shares[SystemLoad_DiskRead];
    for (uint32_t i = 0; i < SystemLoad_DiskRead; ++i)
        Shares[i] = (double)Load->Values[i] / 1e6;

    float Nice = (float)Shares[SystemLoad_CpuNice];
    float User = MIN((float)Shares[SystemLoad_CpuUser], 1.0f - Nice);
    float System = MIN((float)Shares[SystemLoad_CpuSystem], 1.0f - Nice - User);

    float Rates[SystemLoad_Count - SystemLoad_DiskRead];
    for (uint32_t i = 0; i < COUNT(Rates); ++i) {
        bool Disk = i + SystemLoad_DiskRead <= SystemLoad_DiskWritten;
        double Floor = Disk ? 64.0 * 1024 : 1024.0;
        double Ceiling = Disk ? 4.0 * 1024 * 1024 * 1024 : 1024.0 * 1024 * 1024;
        Rates[i] = SystemLoadRateHeight((double)Load->Values[SystemLoad_DiskRead + i], Floor, Ceiling);
    }

    float Pressure[SYSTEM_LOAD_PRESSURES * 2];
    for (uint32_t i = 0; i < COUNT(Pressure); ++i)
        Pressure[i] = SystemLoadPressureHeight(Shares[SystemLoad_Pressures + i]);

    system_load_sample* Sample = &Load->Samples[Load->Head];
    Sample->A = float4{User, Nice, System, (float)Shares[SystemLoad_MemoryUsed]};
    Sample->B = float4{(float)Shares[SystemLoad_MemoryCache], Rates[0], Rates[1], 0};
    Sample->C = float4{Pressure[0], Pressure[1], Pressure[2], Pressure[3]};
    Sample->D = float4{Pressure[4], Pressure[5], Rates[2], Rates[3]};
    Load->Head = (Load->Head + 1) % SYSTEM_LOAD_HISTORY;
    ++Load->Count;

    Load->BatteryCharge      = (float)Shares[SystemLoad_BatteryCharge];
    Load->BatteryCharging    = Shares[SystemLoad_BatteryCharging] > 0;
    Load->BatteryDischarging = Shares[SystemLoad_BatteryDischarging] > 0;
}

static void
SystemLoadResolve(system_load* Load)
{
    metrics_ring_header* Header = Load->Ring.Header;
    uint32_t Count = AtomicLoad32(&Header->SeriesCount);

    for (; Load->SeriesCount < Count; ++Load->SeriesCount) {
        uint32_t* Field = &Load->Fields[Load->SeriesCount];
        *Field = SYSTEM_LOAD_NONE;
        for (uint32_t i = 0; i < SystemLoad_Count; ++i) {
            if (!strncmp(Header->Series[Load->SeriesCount].Name, SystemLoadNames[i], METRICS_NAME_CAPACITY))
                *Field = i;
        }
    }
}

static uint32_t
SystemLoadField(system_load* Load, metrics_record* Record)
{
    return Record->Series < Load->SeriesCount ? Load->Fields[Record->Series] : SYSTEM_LOAD_NONE;
}

static uint64_t
SystemLoadSeek(system_load* Load, uint64_t First, uint64_t Write, uint64_t Since)
{
    metrics_ring* Ring = &Load->Ring;
    uint32_t Passes = 0;

    uint64_t At = Write;
    for (; At > First; --At) {
        metrics_record* Record = Ring->Records + (At - 1) % Ring->Header->Capacity;
        if (Record->Time < Since)
            break;

        if (SystemLoadField(Load, Record) == SystemLoad_NetworkSent && ++Passes > SYSTEM_LOAD_HISTORY)
            break;
    }

    return At;
}

static bool
SystemLoadOpen(system_load* Load)
{
    metrics_ring* Ring = &Load->Ring;
    uint64_t Id = 0;
    if (!Load->Path[0] || !MetricsFileId(Load->Path, &Id))
        return false;

    if (Ring->Header && Ring->Id == Id)
        return true;

    MetricsRingClose(Ring);
    Load->Read = UINT64_MAX;
    Load->SeriesCount = 0;

    return MetricsRingOpenRead(Ring, Load->Path);
}

static void
SystemLoadUpdate(system_load* Load, uint64_t Now)
{
    if (!SystemLoadOpen(Load))
        return;

    metrics_ring* Ring = &Load->Ring;
    uint64_t Write = AtomicLoad64(&Ring->Header->Write);
    uint64_t First = MetricsRingFirst(Ring, Write);
    SystemLoadResolve(Load);

    if (Load->Read < First || Load->Read > Write) {
        Load->Read = SystemLoadSeek(Load, First, Write, Now - 2 * SYSTEM_LOAD_HISTORY * METRICS_HEARTBEAT_NS);
        memset(Load->Values, 0, sizeof(Load->Values));
    }

    for (; Load->Read < Write; ++Load->Read) {
        metrics_record* Record = Ring->Records + Load->Read % Ring->Header->Capacity;
        uint32_t Field = SystemLoadField(Load, Record);
        if (Field == SYSTEM_LOAD_NONE)
            continue;

        Load->Values[Field] = Record->Value;
        if (Field != SystemLoad_NetworkSent)
            continue;

        SystemLoadSample(Load);
        Load->BatteryAt = Record->Time;
        memset(Load->Values, 0, sizeof(Load->Values));
    }

    if (Now > Load->BatteryAt + 5 * METRICS_HEARTBEAT_NS)
        Load->BatteryCharge = 0;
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
    if (App->BarFont && App->BarFont->Scale120 == Scale120 && App->BarFont->LcdOrder == LcdOrder)
        return;

    ui_pack_font* Font = nullptr;
    for (uint32_t i = 0; i < App->BarFontCount && !Font; ++i) {
        if (App->BarFonts[i].Scale120 == Scale120 && App->BarFonts[i].LcdOrder == LcdOrder)
            Font = &App->BarFonts[i];
    }

    if (!Font && App->BarFontCount < BAR_FONT_SLOTS) {
        Font = &App->BarFonts[App->BarFontCount++];
        UiPackFontBuild(Font, &App->Scratch, Scale120, LcdOrder);
    }

    App->BarFont = Font;
    if (Font && Font->Text.Texture)
        UiRenderSetFont(&App->Ui, Font->Text.View, &Font->Font);
    else
        UiRenderSetFont(&App->Ui, nullptr, nullptr);
}

static void
BarFontUpload(rhi_cmdlist Cmd)
{
    if (App->BarFont)
        UiPackFontUpload(App->BarFont, Cmd);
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

    for (uint32_t i = 0; i < COUNT(View->Thumbs); ++i) {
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
        if (i >= MAX_CLIENTS)
            UiText(Ui, Frame.X + 5, Frame.Y + LineHeight + 8, 1, UiHexColor(0xC8C8C8),
                   App->Layout.Slots[i - MAX_CLIENTS].Program);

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
    system_load* Load = &App->SystemLoad;
    if (Load->Count == App->SystemLoadUploaded)
        return;

    uint64_t First = App->SystemLoadUploaded > Load->Count ? 0 : App->SystemLoadUploaded;
    First = MAX(First, Load->Count - MIN(Load->Count, (uint64_t)SYSTEM_LOAD_HISTORY));

    system_load_sample* Samples = (system_load_sample*)RhiMapBuffer(App->SystemLoadSamples);
    for (uint64_t i = First; i < Load->Count; ++i) {
        uint32_t Slot = (uint32_t)(i % SYSTEM_LOAD_HISTORY);
        Samples[Slot] = Load->Samples[Slot];
        RhiBufferMarkWritten(App->SystemLoadSamples, Slot * (uint32_t)sizeof(system_load_sample), (uint32_t)sizeof(system_load_sample));
    }

    RhiUnmapBuffer(App->SystemLoadSamples);
    RhiCmdTransitionBuffer(Cmd, App->SystemLoadSamples, BufferState_Vertex);
    App->SystemLoadUploaded = Load->Count;
}

static void
RenderDrawSystemLoad(rhi_cmdlist Cmd)
{
    if (!App->SystemLoadShown)
        return;

    rhi_rect Scissor{0, 0, App->Screen.Width, App->Screen.Height};
    RhiCmdSetScissor(Cmd, &Scissor);
    RhiCmdBindGraphicsPipeline(Cmd, App->SystemLoadPipeline);
    RhiSetDrawConstant(Cmd, BYTEVIEW(&App->SystemLoadDraw));

    uint64_t Offset = 0;
    RhiCmdBindVertexBuffers(&App->Scratch, Cmd, 0, &App->SystemLoadSamples, 1, &Offset);
    RhiCmdDraw(Cmd, (SYSTEM_LOAD_GRAPHS + SYSTEM_LOAD_PRESSURES) * 6, SYSTEM_LOAD_HISTORY, 0, 0);
}

static void
BatteryDraw(ui_context* Ui, bar_view* Bar, ui_rect Cell, float TopY, float BottomY)
{
    char Level[8];
    snprintf(Level, sizeof(Level), "%.0f%%", (double)Bar->BatteryCharge * 100);

    uint32_t Color = UiHexColor(!Bar->BatteryDischarging ? 0x38D860 : Bar->BatteryCharge <= 0.15f ? 0xFF4040 : 0xC8C8C8);
    float Width = 24;
    float Height = 12;
    float BoltWidth = Bar->BatteryCharging ? 8 : 0;
    float X = Cell.X + floorf((Cell.W - Width - BoltWidth) * 0.5f);
    float Y = TopY + floorf((UiGetTextLineHeight(Ui) - Height) * 0.5f);

    UiFrame(Ui, ui_rect{X, Y, Width, Height}, 1, Color);
    UiRect(Ui, ui_rect{X + Width, Y + 4, 2, Height - 8}, Color);
    UiRect(Ui, ui_rect{X + 2, Y + 2, (Width - 4) * Bar->BatteryCharge, Height - 4}, Color);

    if (Bar->BatteryCharging) {
        float BoltX = X + Width + 4;
        UiRect(Ui, ui_rect{BoltX + 3, Y, 2, 2}, Color);
        UiRect(Ui, ui_rect{BoltX + 2, Y + 2, 2, 2}, Color);
        UiRect(Ui, ui_rect{BoltX + 1, Y + 4, 5, 2}, Color);
        UiRect(Ui, ui_rect{BoltX + 3, Y + 6, 2, 2}, Color);
        UiRect(Ui, ui_rect{BoltX + 2, Y + 8, 2, 2}, Color);
        UiRect(Ui, ui_rect{BoltX + 1, Y + 10, 2, 2}, Color);
    }

    UiText(Ui, Cell.X + floorf((Cell.W - UiTextWidth(Ui, Level, (uint32_t)strlen(Level))) * 0.5f), BottomY, 1, Color, Level);
}

static bool
BarHidden()
{
    client_stack* Stack = LayoutActiveStack(&App->Layout);

    return App->Lock.Serial || ((Stack->Flags & STACK_FLAG_ZOOM) && Stack->ActiveClient && !App->Overview.Open);
}

static void
BarBuildView(bar_view* View)
{
    memset(View, 0, sizeof(*View));

    layout* Layout = &App->Layout;
    client_stack* Stack = LayoutActiveStack(Layout);
    View->Background = Layout->Follow ? COLOR_ACTIVE_FOLLOW : BarTint(Layout->ActiveStackIndex);
    if (BarHidden())
        return;

    View->Shown = true;
    View->Follow = Layout->Follow;
    View->ActiveStack = Layout->ActiveStackIndex;
    View->KeyboardGroup = App->Keyboard.Group;
    for (uint32_t i = 0; i < STACK_COUNT; ++i) {
        if (Layout->Stacks[i].ClientsCount)
            View->UsedStacks |= 1u << i;
    }

    system_load* Load = &App->SystemLoad;
    View->SystemLoadCount = Load->Count;
    View->BatteryCharge = Load->BatteryCharge;
    View->BatteryCharging = Load->BatteryCharging;
    View->BatteryDischarging = Load->BatteryDischarging;

    wall_clock_time Now = GetWallTime();
    snprintf(View->Clock, sizeof(View->Clock), "%02u:%02u:%02u  %02u.%02u.%04u", Now.Hour, Now.Minute, Now.Second, Now.Day,
             Now.Month, Now.Year);

    if (Stack->ActiveClient > MAX_CLIENTS) {
        snprintf(View->Title, sizeof(View->Title), "%s", Layout->Slots[Stack->ActiveClient - MAX_CLIENTS - 1].Program);
    } else if (Stack->ActiveClient) {
        snprintf(View->Title, sizeof(View->Title), "%s", ClientFromId(Stack->ActiveClient)->Title);
    }
}

static void
BarDraw(ui_context* Ui, bar_view* Bar)
{
    uint32_t TextColor = 0xC8C8C8;
    float TextPadding = 4;
    float Scale = (float)ScreenScale(&App->Screen) / 120;
    float Width = (float)App->LogicalWidth;
    float Height = (float)App->Layout.BarHeight;
    float Row = floorf(Height * 0.5f);
    float LineHeight = UiGetTextLineHeight(Ui);
    float TextY = floorf((Height - LineHeight) * 0.5f * Scale) / Scale;
    float TopY = floorf((Row - LineHeight) * 0.5f * Scale) / Scale;
    float BottomY = Row + floorf((Height - Row - LineHeight) * 0.5f * Scale) / Scale;
    bool German = Bar->KeyboardGroup == 1;
    const char* Language = German ? "DE" : "EN";
    float LanguageX = Width - UiTextWidth(Ui, Language, 2) - TextPadding * 2;
    bool Battery = Bar->BatteryCharge > 0;
    float BatteryX = LanguageX - (Battery ? UiTextWidth(Ui, "100%", 4) + TextPadding * 2 : 0);
    float Gap = 4;
    float Padding = 5;
    float Available = BatteryX - Width * 0.5f - (SYSTEM_LOAD_GRAPHS + 1) * Gap;
    float ColumnWidth = Available >= SYSTEM_LOAD_GRAPHS * SYSTEM_LOAD_HISTORY * 2 ? 2 : 1;
    float GraphWidth = SYSTEM_LOAD_HISTORY * ColumnWidth;
    float RightX = BatteryX - SYSTEM_LOAD_GRAPHS * (GraphWidth + Gap) - Gap;
    bool Graphs = RightX >= Width * 0.5f;
    if (!Graphs)
        RightX = BatteryX;

    UiRectGloss(Ui, ui_rect{0, 0, RightX, Row}, UiHexColor(Bar->Background), 0, false);
    UiRectGloss(Ui, ui_rect{0, Row, RightX, Height - Row}, UiHexColor(BAR_TITLE_COLOR), 0, false);
    UiRect(Ui, ui_rect{0, Row - 1, RightX, 1}, UiHexColor(BAR_COLOR));
    UiRect(Ui, ui_rect{RightX, 0, LanguageX - RightX, Height}, UiHexColor(BAR_COLOR));
    UiRect(Ui, ui_rect{LanguageX, 0, Width - LanguageX, Height}, UiHexColor(German ? 0xFFFFFF : BAR_COLOR));
    UiText(Ui, LanguageX + TextPadding, TextY, 1, UiHexColor(German ? BAR_COLOR : TextColor), Language);

    if (Battery)
        BatteryDraw(Ui, Bar, ui_rect{BatteryX, 0, LanguageX - BatteryX, Height}, TopY, BottomY);

    uint32_t TopText = UiHexColor(Bar->Follow ? BAR_COLOR : 0xFFFFFF);
    uint32_t EmptyText = UiMix(TopText, UiHexColor(Bar->Background), 0.5f);
    float BoxWidth = floorf(UiTextWidth(Ui, "0", 1) + 10);
    float BoxX = TextPadding * 4 + UiTextWidth(Ui, Bar->Clock, (uint32_t)strlen(Bar->Clock));

    UiPushClipRect(Ui, ui_rect{0, 0, RightX - TextPadding, Height});
    UiText(Ui, TextPadding * 2, TopY, 1, TopText, Bar->Clock);

    for (uint32_t i = 0; i < STACK_COUNT; ++i) {
        bool Active = i == Bar->ActiveStack;
        ui_rect Box{BoxX + i * (BoxWidth + 3), 3, BoxWidth, Row - 7};
        UiGlossButton(Ui, Box, UiHexColor(Active ? 0xFFFFFF : Bar->Background), 3, Active);

        char Digit[2]{(char)('1' + i), 0};
        uint32_t DigitColor = Active ? UiHexColor(BAR_COLOR) : ((Bar->UsedStacks >> i) & 1 ? TopText : EmptyText);
        UiText(Ui, Box.X + floorf((BoxWidth - UiTextWidth(Ui, Digit, 1)) * 0.5f), TopY - 1, 1, DigitColor, Digit);
    }

    UiText(Ui, TextPadding * 2, BottomY, 1, UiHexColor(BAR_COLOR), Bar->Title);
    UiPopClipRect(Ui);

    if (Graphs) {
        App->SystemLoadShown = true;
        App->SystemLoadDraw = system_load_draw{
            .OutputSize = float2{(float)App->Screen.Width, (float)App->Screen.Height},
            .Origin = float2{RightX + Gap, Padding},
            .Scale = Scale,
            .ColumnWidth = ColumnWidth,
            .Gap = Gap,
            .PressureHeight = 8,
            .PressureGap = 2,
            .Height = Height - Padding * 2,
            .Head = App->SystemLoad.Head,
        };
    }
}

static void
RenderBuildUi()
{
    ui_context* Ui = &App->Ui;
    layout* Layout = &App->Layout;
    client_stack* Stack = LayoutActiveStack(Layout);

    BarFontSelect(ScreenScale(&App->Screen), BarLcdOrder());
    UiBeginFrame(Ui, App->Screen.Width, App->Screen.Height, (float)ScreenScale(&App->Screen) / 120, float2{});

    bool Locked = App->Lock.Serial != 0;
    overview_view Overview;
    OverviewBuildView(&Overview);
    if (Overview.Open)
        OverviewDraw(Ui, &Overview);

    if (memcmp(&Overview, &App->UiShownOverview, sizeof(Overview))) {
        FrameDamageAdd(rect{0, 0, App->LogicalWidth, App->LogicalHeight});
        App->UiShownOverview = Overview;
    }

    rect Slots[MAX_SLOTS]{};
    for (uint32_t i = 0; i < Layout->SlotsCount && !Locked && !Overview.Open; ++i) {
        layout_client* Slot = LayoutClient(Layout, (uint16_t)(MAX_CLIENTS + 1 + i));
        if (!Slot->Used || !Slot->Visible)
            continue;

        rect Rect = Slot->Bounds;
        Slots[i] = Rect;
        UiFrame(Ui, ui_rect{(float)Rect.X, (float)Rect.Y, (float)Rect.Width, (float)Rect.Height}, (float)BORDER_WIDTH,
                UiHexColor(0x404040));
        UiText(Ui, (float)Rect.X + 10, (float)Rect.Y + 10, 1, UiHexColor(0xC8C8C8), Layout->Slots[i].Program);
    }

    if (memcmp(Slots, App->UiShownSlots, sizeof(Slots))) {
        FrameDamageAdd(rect{0, 0, App->LogicalWidth, App->LogicalHeight});
        memcpy(App->UiShownSlots, Slots, sizeof(Slots));
    }

    uint32_t Border = Locked || Overview.Open ? COLOR_NONE : LayoutBorderColor(Layout);
    rect Bounds{};
    if (Border != COLOR_NONE && Stack->ActiveClient) {
        Bounds = LayoutClient(Layout, Stack->ActiveClient)->Bounds;
        UiFrame(Ui, ui_rect{(float)Bounds.X, (float)Bounds.Y, (float)Bounds.Width, (float)Bounds.Height},
                (float)BORDER_WIDTH, UiHexColor(Border));
    }

    bar_view Bar;
    BarBuildView(&Bar);
    App->SystemLoadShown = false;
    if (Bar.Shown)
        BarDraw(Ui, &Bar);

    menu_view Menu;
    MenuBuildView(&App->Menu, &Menu);
    if (Menu.Open && !Locked) {
        MenuDraw(Ui, &Menu, (float)App->LogicalWidth, UiHexColor(Bar.Background));
        App->SystemLoadShown = false;
    }

    UiEndFrame(Ui);

    if (memcmp(&Menu, &App->UiShownMenu, sizeof(Menu)) || (Menu.Open && Bar.Background != App->UiShownBar.Background)) {
        FrameDamageAdd(rect{0, 0, App->LogicalWidth, MENU_HEIGHT});
        App->UiShownMenu = Menu;
    }

    if (memcmp(&Bar, &App->UiShownBar, sizeof(Bar))) {
        FrameDamageAdd(rect{0, 0, App->LogicalWidth, Layout->BarHeight});
        App->UiShownBar = Bar;
    }

    if (memcmp(&Bounds, &App->UiShownBorder, sizeof(rect)) || Border != App->UiShownBorderColor) {
        FrameDamageBorder(App->UiShownBorder);
        FrameDamageBorder(Bounds);
        App->UiShownBorder = Bounds;
        App->UiShownBorderColor = Border;
    }
}
