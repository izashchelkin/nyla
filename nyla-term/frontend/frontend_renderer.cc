static uint32_t
ReadChoice(profile_store* Store, const char* Name, const char** Names, uint32_t Count)
{
    return SettingChoice(Store->Directory, Name, Names, Count);
}

static bool
OpenFont(text_font* Font, alloc* Scratch, uint32_t Family, uint32_t Dpi, uint32_t LcdOrder)
{
    char Name[64];
    snprintf(Name, sizeof(Name), "%s-11pt", FontNames[Family]);

    return FontOpen(Font, Scratch, Name, Dpi, LcdOrder);
}

static uint32_t
ScaleIndex(uint32_t Scale)
{
    uint32_t Best = 0;
    for (uint32_t i = 1; i < COUNT(ScaleValues); ++i) {
        if (abs((int)ScaleValues[i] - (int)Scale) < abs((int)ScaleValues[Best] - (int)Scale))
            Best = i;
    }

    return Best;
}

static void
ScanFonts(frontend_renderer* Renderer, alloc* Scratch)
{
    for (uint32_t Family = 0; Family < COUNT(FontNames); ++Family) {
        char Name[64];
        snprintf(Name, sizeof(Name), "%s-11pt", FontNames[Family]);
        Renderer->FontAvailable[Family] = 0;

        for (uint32_t Scale = 0; Scale < COUNT(ScaleValues); ++Scale) {
            for (uint32_t Lcd = 0; Lcd < 2; ++Lcd) {
                if (FontPackAvailable(Scratch, Name, 96 * ScaleValues[Scale] / 100, Lcd))
                    Renderer->FontAvailable[Family] |= (uint8_t)FONT_AVAILABLE(Scale, Lcd);
            }
        }
    }
}

static bool
ResolveFont(frontend_renderer* Renderer, uint32_t Family, uint32_t Rendering, uint32_t Scaling, uint32_t* UiScale,
            uint32_t* LcdOrder)
{
    uint32_t Desired = Scaling ? ScaleValues[Scaling - 1] : WinGetContentScale();
    uint32_t Order = Rendering ? Rendering - 1 : WinGetSubpixelOrder();
    uint32_t Mask = Renderer->FontAvailable[Family];
    for (uint32_t Pass = 0; Pass < 2; ++Pass) {
        uint32_t Lcd = (Order != FONT_LCD_NONE) != (Pass != 0);
        uint32_t Best = COUNT(ScaleValues);
        for (uint32_t Scale = 0; Scale < COUNT(ScaleValues); ++Scale) {
            if (!(Mask & FONT_AVAILABLE(Scale, Lcd)))
                continue;

            if (Best == COUNT(ScaleValues) || abs((int)ScaleValues[Scale] - (int)Desired) < abs((int)ScaleValues[Best] - (int)Desired))
                Best = Scale;
        }

        if (Best == COUNT(ScaleValues))
            continue;

        *UiScale = ScaleValues[Best];
        *LcdOrder = !Lcd ? FONT_LCD_NONE : Order ? Order : FONT_LCD_RGB;

        return true;
    }

    return false;
}

static bool
SetTheme(frontend* App, uint32_t Theme)
{
    DASSERT(Theme < COUNT(ThemeNames));
    uint32_t Palette[CELL_COLOR_COUNT];
    if (!ThemeLoad(&App->Scratch, Palette, Theme))
        return false;

    if (!SaveSetting(App->BackendPicker.Store, "theme", Theme ? ThemeNames[Theme] : nullptr))
        return false;

    App->Connection.Flags |= CONNECTION_PALETTE_WANTED;

    return true;
}

alignas(4) static uint8_t CellVertexCode[] = {
#include RHI_SHADER(cell.vs.hlsl)
};

alignas(4) static uint8_t CellPixelCode[] = {
#include RHI_SHADER(cell.ps.hlsl)
};

alignas(4) static uint8_t CellLcdPixelCode[] = {
#include RHI_SHADER(cell_lcd.ps.hlsl)
};

alignas(4) static uint8_t ScrollbarVertexCode[] = {
#include RHI_SHADER(scrollbar.vs.hlsl)
};

alignas(4) static uint8_t ScrollbarPixelCode[] = {
#include RHI_SHADER(scrollbar.ps.hlsl)
};

static void
CreateCellPipeline(frontend* App)
{
    frontend_renderer* Renderer = &App->Renderer;
    byteview Code = Renderer->LcdOrder ? byteview{CellLcdPixelCode, sizeof(CellLcdPixelCode)}
                                       : byteview{CellPixelCode, sizeof(CellPixelCode)};
    Renderer->CellPixel = RhiCreateShader(Shader_Pixel, Code);
    static_assert(sizeof(instance) == 12);

    rhi_vertex_binding_desc Binding{0, sizeof(instance), PerInstance};
    rhi_vertex_attribute_desc Attributes[] = {
        rhi_vertex_attribute_desc{0, "POSITION"_s, R32G32B32Uint, offsetof(instance, Cell)},
    };

    rhi_texture_format Format = B8G8R8A8_sRGB;
    Renderer->Pipeline = RhiCreateGraphicsPipeline(
        &App->Scratch, "Terminal", Renderer->CellVertex, Renderer->CellPixel, &Binding, 1, Attributes, COUNT(Attributes),
        &Format, 1, Renderer->LcdOrder ? Pipeline_DualSourceBlend : (rhi_pipeline_flags)0, TextureFormatNone);
}

static bool
LoadFont(frontend* App, text_font* Font, uint32_t Zoom)
{
    frontend_renderer* Renderer = &App->Renderer;
    uint32_t Dpi = 96 * Renderer->UiScale * Zoom / 10000;
    if (!OpenFont(Font, &App->Scratch, Renderer->Family, Dpi, Renderer->LcdOrder))
        return false;

    FontInit(Font, &App->Scratch);

    return true;
}

static void
ScrollbarInstances(frontend* App, scrollbar* Bar, instance* Instances, uint32_t* Count)
{
    Instances[(*Count)++] = instance{0, (uint32_t)Bar->Height, App->Renderer.Palette[CELL_SCROLL_TRACK]};
    uint32_t Shade = App->Renderer.Palette[((App->Screen.Flags & VIEW_SCROLLBAR_DRAGGING) != 0) ? CELL_SCROLL_DRAG : CELL_SCROLL_THUMB];
    Instances[(*Count)++] = instance{(uint32_t)(Bar->ThumbTop - Bar->Top), (uint32_t)Bar->ThumbHeight, Shade};
    frontend_search* Search = &App->Search;
    if (!(Search->Flags & SEARCH_OPEN) || !(Search->Flags & SEARCH_READY) || !Search->Size)
        return;

    int32_t Previous = -1;
    int32_t Scale = (int32_t)UiPixels(&App->Renderer, 1);
    int32_t MarkerHeight = (int32_t)UiPixels(&App->Renderer, 4);
    uint32_t Rows = App->Screen.CellCols ? Search->OverviewTotal / App->Screen.CellCols : 0;
    uint32_t Height = MinU32((uint32_t)Bar->Height, Rows * App->Renderer.Font->CellHeight);
    for (uint32_t i = 0; i < SEARCH_OVERVIEW_BINS; ++i) {
        if (!(Search->Bins[i / 8] & (1u << (i % 8))))
            continue;

        int32_t Center = (int32_t)((2ull * i + 1) * Height / (2ull * SEARCH_OVERVIEW_BINS));
        int32_t Y = MaxI32(0, MinI32(Bar->Height - MarkerHeight, Center - MarkerHeight / 2));
        if (Y == Previous)
            continue;

        Instances[(*Count)++] = instance{(uint32_t)Y, (uint32_t)MarkerHeight, App->Renderer.Palette[CELL_SEARCH_OUTLINE]};
        Instances[(*Count)++] = instance{(uint32_t)(Y + Scale), (uint32_t)(MarkerHeight - 2 * Scale), App->Renderer.Palette[CELL_SEARCH_BG]};
        Previous = Y;
    }

    if (((Search->Flags & SEARCH_FOUND) != 0) && Search->Total && App->Screen.CellCols) {
        int32_t CurrentHeight = (int32_t)UiPixels(&App->Renderer, 6);
        uint32_t Row = (uint32_t)(Search->First / App->Screen.CellCols);
        uint32_t TotalRows = Search->Total / App->Screen.CellCols;
        uint32_t Center = (uint32_t)((2ull * Row + 1) * Bar->Height / (2ull * MaxU32(TotalRows, (uint32_t)App->Screen.Rows)));
        int32_t Y = MaxI32(0, MinI32(Bar->Height - CurrentHeight, (int32_t)Center - CurrentHeight / 2));
        Instances[(*Count)++] = instance{(uint32_t)Y, (uint32_t)CurrentHeight, App->Renderer.Palette[CELL_SEARCH_CURRENT_OUTLINE]};
        Instances[(*Count)++] = instance{(uint32_t)(Y + Scale), (uint32_t)(CurrentHeight - 2 * Scale), App->Renderer.Palette[CELL_SEARCH_CURRENT_BG]};
    }
}

static void
ResizeView(frontend* App, uint32_t Cols, uint32_t Rows)
{
    viewport* Screen = &App->Screen;
    Screen->Cols = Cols;
    Screen->Rows = Rows;
}

static void
Resize(frontend* App, uint32_t Width, uint32_t Height)
{
    viewport* Screen = &App->Screen;
    frontend_renderer* Renderer = &App->Renderer;
    Screen->Flags &= ~(VIEW_SCROLLBAR_PRESSED | VIEW_SCROLLBAR_DRAGGING);
    Renderer->Flags &= ~(RENDERER_OUTPUT_VALID);
    Renderer->Width = Width;
    Renderer->Height = Height;

    uint32_t Padding = ContentPadding(Renderer);
    uint32_t GridCols = (Width > 2 * Padding ? Width - 2 * Padding : 0) / Renderer->Font->CellWidth;
    uint32_t Cols = MaxU32(1u, MinU32(1023u, GridCols > 1 ? GridCols - 1 : 0));
    uint32_t Rows = MaxU32(1u, MinU32(512u, (Height > 2 * Padding ? Height - 2 * Padding : 0) / Renderer->Font->CellHeight));

    Rows = MaxU32(1u, Rows - 1);
    if (Cols != Screen->Cols || Rows != Screen->Rows) {
        Renderer->Flags &= ~(RENDERER_CONTENT_VALID);
        Renderer->Flags |= RENDERER_DIRTY;
        ResizeView(App, Cols, Rows);
        RequestViewResize(App);

        if (App->Search.Flags & SEARCH_OPEN)
            App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;

        Screen->Flags &= ~(VIEW_SELECTED | VIEW_SELECTING);
        Screen->Scroll = MinU32(Screen->Scroll, Screen->HistoryRows);
    }

    uint32_t Capacity = Cols * (Rows + 2) * 6 + 1 + 2 + 1 + SEARCH_OVERVIEW_BINS * 2 + 4;
    if (Capacity > Renderer->InstanceCapacity) {
        Capacity = MaxU32(Capacity, Renderer->InstanceCapacity + Renderer->InstanceCapacity / 2);

        if (Renderer->Instances)
            RhiDestroyBuffer(Renderer->Instances);

        Renderer->Instances = RhiCreateBuffer("TerminalCells", (uint64_t)Capacity * sizeof(instance),
                                         BufferUsage_Vertex, MemoryUsage_CpuToGpuCached);

        Renderer->InstanceCapacity = Capacity;
    }

    Renderer->Flags |= RENDERER_REDRAW | RENDERER_URGENT;
}

static uint32_t
RuleInstance(instance* Out, uint32_t Row, uint32_t Shape, uint32_t Color)
{
    Instance(Out, 0, Row, (Instance_Rule << 12) | Shape, Color);
    Out->Cell += DRAW_CELL_FIXED;

    return 1;
}

static bool
CursorVisible(frontend* App, uint64_t Now)
{
    return !(App->Search.Flags & SEARCH_OPEN) && AcceptInput(App) && !App->Screen.Scroll && ((App->Screen.Flags & VIEW_CURSOR_VISIBLE) != 0) &&
           ((Now - App->Renderer.CursorBlinkStart) / 600000 % 2 == 0 || (uint32_t)App->Screen.CursorStyle % 2);
}

static scrollbar
Scrollbar(frontend* App)
{
    viewport* Screen = &App->Screen;
    frontend_renderer* Renderer = &App->Renderer;
    scrollbar Bar{};
    Bar.Width = ContentLeft(App);
    Bar.TrackWidth = MaxU32(UiPixels(Renderer, 2), Renderer->Font->CellWidth / 2);
    Bar.TrackLeft = (Bar.Width - Bar.TrackWidth) / 2;
    Bar.Top = ContentTop(App);
    Bar.Height = Screen->Rows * Renderer->Font->CellHeight;

    uint32_t Units = Screen->Rows * 8;
    uint32_t History = ((Screen->Flags & VIEW_IN_ALT_SCREEN) != 0) ? 0 : Screen->HistoryRows;
    uint32_t Thumb = MaxU32(MinU32(16u, Units), (uint32_t)((uint64_t)Units * Screen->Rows / (History + Screen->Rows)));
    double Scroll = MinF64((double)Screen->Scroll + Screen->ScrollSubcell, (double)History);
    Bar.Begin = History ? (uint32_t)((History - Scroll) * (Units - Thumb) / History) : 0;
    Bar.End = Bar.Begin + Thumb;
    Bar.ThumbTop = Bar.Top + Bar.Begin * Renderer->Font->CellHeight / 8;
    Bar.ThumbHeight = Bar.End * Renderer->Font->CellHeight / 8 - (Bar.ThumbTop - Bar.Top);

    return Bar;
}

static decoded_cell
ViewScreenCell(frontend* App, uint32_t Col, uint32_t Row)
{
    viewport* Screen = &App->Screen;
    session_state* W = &App->SessionState;
    if (!(W->Flags & SESSION_READY))
        return decoded_cell{32, CELL_DEFAULT_FG, CELL_DEFAULT_BG, 0};

    if (!Screen->Generation)
        return decoded_cell{32, CELL_DEFAULT_FG, CELL_DEFAULT_BG, 0};

    int32_t SourceRow = ViewRow(App, Row);
    if (Col >= Screen->CellCols || SourceRow < 0 || SourceRow >= (int32_t)(Screen->CellRows + Screen->ExtraRow))
        return decoded_cell{32, CELL_DEFAULT_FG, CELL_DEFAULT_BG, 0};

    decoded_cell Cell = Screen->Cells[(uint64_t)SourceRow * Screen->CellCols + Col];
    if ((Cell.Attrs & Attr_Wide) && Col + 1 >= Screen->Cols)
        return decoded_cell{32, CELL_DEFAULT_FG, CELL_DEFAULT_BG, 0};

    return Cell;
}

static uint32_t
SettingsCount(settings_picker* P)
{
    switch (P->Page) {
    case SETTINGS_PAGE_RENDERING: {
        return 1 + COUNT(FontLcdNames);
    } break;

    case SETTINGS_PAGE_SCALE: {
        return 1 + COUNT(ScaleNames);
    } break;

    case SETTINGS_PAGE_THEME: {
        return COUNT(ThemeNames);
    } break;

    case SETTINGS_PAGE_FONT: {
        return COUNT(FontNames);
    } break;

    default: {
        DASSERT(false);
        return 0;
    } break;
    }
}

static uint32_t
PanelTop(frontend* App)
{
    viewport* Screen = &App->Screen;
    if (App->Clipboard.Flags & CLIPBOARD_PASTE_CONFIRM)
        return 0;

    if (PickerOpen(App)) {
        uint32_t Count = ((App->SettingsPicker.Flags & SETTINGS_PICKER_OPEN) != 0)  ? SettingsCount(&App->SettingsPicker)
                         : ((App->BackendPicker.Flags & BACKEND_PICKER_OPEN) != 0) ? App->BackendPicker.Count
                                                                                    : App->SessionState.SessionCount;
        return Screen->Rows - MinU32((uint32_t)Screen->Rows, 1u + MinU32(Count, 5u));
    }

    if (App->SessionState.Flags & SESSION_SIZE_MISMATCH)
        return 0;

    return Screen->Rows;
}

static bool
SettingsAvailable(frontend* App, uint32_t Index)
{
    frontend_renderer* Renderer = &App->Renderer;
    uint32_t Mask = Renderer->FontAvailable[Renderer->Family];
    switch (App->SettingsPicker.Page) {
    case SETTINGS_PAGE_FONT: {
        return Renderer->FontAvailable[Index] != 0;
    } break;

    case SETTINGS_PAGE_RENDERING: {
        uint32_t LcdOrder = Index ? Index - 1 : WinGetSubpixelOrder();
        return (Mask & (LcdOrder ? FONT_AVAILABLE_LCD : FONT_AVAILABLE_GRAYSCALE)) != 0;
    } break;

    case SETTINGS_PAGE_SCALE: {
        uint32_t Scale = Index ? Index - 1 : ScaleIndex(WinGetContentScale());
        return (Mask & FONT_AVAILABLE(Scale, Renderer->LcdOrder != FONT_LCD_NONE)) != 0;
    } break;

    case SETTINGS_PAGE_THEME: {
        return ((App->SettingsPicker.Themes >> Index) & 1) != 0;
    } break;

    default: {
        return true;
    } break;
    }
}

static uint32_t
SettingsCurrent(frontend* App)
{
    switch (App->SettingsPicker.Page) {
    case SETTINGS_PAGE_RENDERING: {
        return App->Renderer.Rendering;
    } break;

    case SETTINGS_PAGE_SCALE: {
        return App->Renderer.Scaling;
    } break;

    case SETTINGS_PAGE_THEME: {
        return App->Renderer.Theme;
    } break;

    case SETTINGS_PAGE_FONT: {
        return App->Renderer.Family;
    } break;

    default: {
        DASSERT(false);
        return 0;
    } break;
    }
}

static void
TextRow(frontend* App, char* Text, uint16_t Bg, decoded_cell* Cells)
{
    uint32_t Size = (uint32_t)strlen(Text);
    for (uint32_t Col = 0; Col < App->Screen.Cols; ++Col)
        Cells[Col] = decoded_cell{Col < Size ? (uint32_t)(uint8_t)Text[Col] : 32u, CELL_DEFAULT_FG, Bg, 0};
}

static void
PickerRow(frontend* App, uint32_t Row, decoded_cell* Cells)
{
    viewport* Screen = &App->Screen;
    session_picker* SessionPicker = &App->SessionPicker;
    session_state* T = &App->SessionState;
    char Text[256];
    char Right[32];
    Right[0] = 0;
    uint16_t Bg = CELL_STATUS_INACTIVE_BG;
    bool Dim = false;

    settings_picker* Settings = &App->SettingsPicker;
    backend_picker* S = &App->BackendPicker;
    if (Settings->Flags & SETTINGS_PICKER_OPEN) {
        bool Rendering = Settings->Page == SETTINGS_PAGE_RENDERING;
        bool Scaling = Settings->Page == SETTINGS_PAGE_SCALE;
        bool Theme = Settings->Page == SETTINGS_PAGE_THEME;
        if (!Row && (Settings->Flags & SETTINGS_PICKER_MISSING) && !SettingsAvailable(App, Settings->Choice)) {
            snprintf(Text, sizeof(Text), "%s data missing; download it to use this setting", Theme ? "Theme" : "Font");
        } else if (!Row && (Settings->Flags & SETTINGS_PICKER_MISSING)) {
            snprintf(Text, sizeof(Text), "Cannot apply setting; check installed files and settings directory");
        } else if (!Row) {
            snprintf(Text, sizeof(Text), "%s | C-q next page | n/p move | RET select | C-g back",
                     Rendering ? "font rendering" : Scaling ? "display scale" : Theme ? "theme" : "font");
        } else {
            uint32_t Visible = ClampU32(Screen->Rows - 1u, 1u, 5u);
            uint32_t First = Settings->Choice >= Visible ? Settings->Choice - Visible + 1 : 0;
            uint32_t Index = First + Row - 1;
            if (Index >= SettingsCount(Settings)) {
                Text[0] = 0;
            } else {
                char Name[64];
                if (Theme || Settings->Page == SETTINGS_PAGE_FONT) {
                    snprintf(Name, sizeof(Name), "%s", Theme ? ThemeNames[Index] : FontNames[Index]);
                } else if (Index) {
                    snprintf(Name, sizeof(Name), "%s", Rendering ? FontLcdNames[Index - 1] : ScaleNames[Index - 1]);
                } else if (Rendering) {
                    snprintf(Name, sizeof(Name), "system (%s)", FontLcdNames[WinGetSubpixelOrder()]);
                } else {
                    snprintf(Name, sizeof(Name), "system (%u%%)", WinGetContentScale());
                }

                Dim = !SettingsAvailable(App, Index);
                snprintf(Text, sizeof(Text), "%c %s%s", Index == Settings->Choice ? '>' : ' ', Name,
                         Index == SettingsCurrent(App) ? " (current)" : "");
                if (Dim)
                    snprintf(Right, sizeof(Right), "%s DATA MISSING ", Theme ? "THEME" : "FONT");

                if (Index == Settings->Choice)
                    Bg = CELL_STATUS_BG;
            }
        }
    } else if (S->Flags & BACKEND_PICKER_OPEN) {
        if (!Row) {
            if (S->Error[0])
                snprintf(Text, sizeof(Text), "%s", S->Error);
            else if (S->Flags & BACKEND_PICKER_CREATING)
                snprintf(Text, sizeof(Text), "New backend (letters, digits, - or _): %s_", S->Name);
            else
                snprintf(Text, sizeof(Text), "terminal backends | C-n/C-p move | c new | RET select | C-g back");
        } else {
            uint32_t Visible = ClampU32(Screen->Rows - 1u, 1u, 5u);
            uint32_t First = S->Choice >= Visible ? S->Choice - Visible + 1 : 0;
            uint32_t Index = First + Row - 1;
            if (Index >= S->Count) {
                Text[0] = 0;
            } else {
                snprintf(Text, sizeof(Text), "%c %s%s", Index == S->Choice ? '>' : ' ', S->Items[Index].Name,
                         Index == S->Current ? " (current)" : "");

                if (Index == S->Choice)
                    Bg = CELL_STATUS_BG;
            }
        }
    } else if (!Row && S->Error[0]) {
        snprintf(Text, sizeof(Text), "%s", S->Error);
    } else if (!Row && ((SessionPicker->Flags & SESSION_PICKER_KILL_PENDING) != 0)) {
        snprintf(Text, sizeof(Text), "Kill session @%u? (y/n)", SessionPicker->KillTarget);
    } else if (!Row) {
        snprintf(
            Text, sizeof(Text),
            "terminal sessions | C-o backends | C-q settings | n/p switch | c new | x kill | C-c copy pid | C-n/C-p preview | RET select | C-g back");
    } else {
        uint32_t Visible = MinU32((uint32_t)T->SessionCount, MinU32(Screen->Rows - 1u, 5u));
        uint32_t Center = Visible / 2;
        uint32_t First = SessionPicker->Choice - MinU32((uint32_t)SessionPicker->Choice, Center);
        First = MinU32(First, T->SessionCount - Visible);
        uint32_t Index = First + Row - 1;
        if (Index >= T->SessionCount) {
            Text[0] = 0;
        } else {
            session_info* W = T->Sessions + Index;
            snprintf(Text, sizeof(Text), "%c @%u  %s%s", Index == SessionPicker->Choice ? '>' : ' ', W->Id, W->Name,
                     ((T->Flags & SESSION_READY) != 0) && W->Id == T->SessionId ? " (current)" : "");

            if (Index == SessionPicker->Choice)
                Bg = CELL_STATUS_BG;

            if (W->Pid)
                snprintf(Right, sizeof(Right), "%u ", W->Pid);
        }
    }

    TextRow(App, Text, Bg, Cells);

    for (uint32_t Col = 0; Dim && Col < Screen->Cols; ++Col)
        Cells[Col].Fg = 8;

    uint32_t RightSize = (uint32_t)strlen(Right);
    uint32_t TextSize = (uint32_t)strlen(Text);
    if (!RightSize || TextSize + 1 + RightSize > Screen->Cols)
        return;

    for (uint32_t i = 0; i < RightSize; ++i)
        Cells[Screen->Cols - RightSize + i].Codepoint = (uint32_t)(uint8_t)Right[i];
}

static void
SizeRow(frontend* App, uint32_t Row, decoded_cell* Cells)
{
    char Text[160];

    if (!Row)
        snprintf(Text, sizeof(Text), "Terminal size changed in another frontend.");
    else if (Row == 1)
        snprintf(Text, sizeof(Text), "Backend: %u x %u. This view: %u x %u.", App->Screen.CellCols, App->Screen.CellRows,
                 App->Screen.Cols, App->Screen.Rows);
    else if (Row == 3)
        snprintf(Text, sizeof(Text), "Press Enter to use this view's size. C-x opens the picker.");
    else
        Text[0] = 0;

    TextRow(App, Text, CELL_STATUS_INACTIVE_BG, Cells);
}

static uint32_t
PastePreviewLine(frontend* App, uint32_t At, decoded_cell* Cells)
{
    frontend_clipboard* Clipboard = &App->Clipboard;
    uint8_t* Bytes = Clipboard->PasteBytes;
    uint32_t Size = Clipboard->PasteSize;
    uint32_t Cols = App->Screen.Cols;
    uint32_t Col = 0;
    uint32_t Previous = 0;

    if (Cells) {
        for (uint32_t i = 0; i < Cols; ++i)
            Cells[i] = decoded_cell{32, CELL_DEFAULT_FG, CELL_STATUS_INACTIVE_BG, 0};
    }

    while (At < Size) {
        uint8_t Byte = Bytes[At];
        if (Byte == '\n' || Byte == '\r') {
            if (Cells && Col < Cols)
                Cells[Col] = decoded_cell{0xb6, CELL_DEFAULT_FG, CELL_STATUS_INACTIVE_BG, Attr_Dim};

            return At + 1 + (Byte == '\r' && At + 1 < Size && Bytes[At + 1] == '\n');
        }

        uint32_t Cp;
        uint32_t Length = Utf8Decode(Bytes + At, Size - At, &Cp);
        uint32_t Width = CodepointWidth(Cp);
        if (!Width) {
            if (Cells && Col && CodepointAttaches(Cp))
                Cells[Previous].Codepoint = CodepointAttach(Cells[Previous].Codepoint, Cp);

            At += Length;
            continue;
        }

        bool Control = Byte < 32 || Byte == 127;
        if (Byte == '\t') {
            Width = MinU32(8u - Col % 8, Cols - Col);
        } else if (Control) {
            Width = 2;
        }

        if (Width > Cols) {
            Cp = 0xfffd;
            Width = 1;
            Control = false;
        }

        if (Col == Cols || Width > Cols - Col)
            break;

        if (Cells && Byte != '\t') {
            if (Control) {
                Cells[Col] = decoded_cell{'^', PASTE_CONTROL_FG, CELL_STATUS_INACTIVE_BG, Attr_Bold};
                Cells[Col + 1] = decoded_cell{Byte == 127 ? '?' : (uint32_t)Byte + 64, PASTE_CONTROL_FG, CELL_STATUS_INACTIVE_BG, Attr_Bold};
            } else {
                Cells[Col] = decoded_cell{Cp, CELL_DEFAULT_FG, CELL_STATUS_INACTIVE_BG, Width == 2 ? Attr_Wide : 0u};
                if (Width == 2)
                    Cells[Col + 1] = decoded_cell{0, CELL_DEFAULT_FG, CELL_STATUS_INACTIVE_BG, Attr_Continuation};
            }
        }

        Previous = Col;
        Col += Width;
        At += Length;
    }

    return At;
}

static void
LayoutPaste(frontend* App)
{
    frontend_clipboard* Clipboard = &App->Clipboard;
    if (Clipboard->PasteCols != App->Screen.Cols) {
        if (!Clipboard->PasteAlloc.Begin)
            Clipboard->PasteAlloc = AllocAlloc(MEMCHUNK_SIZE);

        RewindAlloc(&Clipboard->PasteAlloc);
        Clipboard->PasteOffsets = PUSH_ALLOC_UNINITIALIZED(&Clipboard->PasteAlloc, uint32_t, Clipboard->PasteSize + 1);
        Clipboard->PasteRows = 0;
        Clipboard->PasteCols = App->Screen.Cols;

        for (uint32_t At = 0; At < Clipboard->PasteSize;) {
            Clipboard->PasteOffsets[Clipboard->PasteRows++] = At;
            uint32_t Next = PastePreviewLine(App, At, nullptr);
            DASSERT(Next > At);
            At = Next;
        }
    }

    uint32_t Visible = MaxU32(1u, (uint32_t)App->Screen.Rows - 1);
    Clipboard->PasteScroll = MinU32(Clipboard->PasteScroll, Clipboard->PasteRows - MinU32(Clipboard->PasteRows, Visible));
}

static uint32_t
HintCells(decoded_cell* Cells, uint32_t Col, byteview Text, uint16_t Attrs)
{
    for (uint64_t i = 0; i < Text.Size; ++i)
        Cells[Col++] = decoded_cell{Text.Data[i], CELL_DEFAULT_FG, CELL_STATUS_BG, Attrs};

    return Col;
}

static void
PasteConfirmRow(frontend* App, uint32_t Row, decoded_cell* Cells)
{
    frontend_clipboard* Clipboard = &App->Clipboard;
    if (!Row) {
        char Text[96];
        snprintf(Text, sizeof(Text), "Paste %u line%s (%u bytes)?", Clipboard->PasteLines, Clipboard->PasteLines == 1 ? "" : "s",
                 Clipboard->PasteSize);
        TextRow(App, Text, CELL_STATUS_BG, Cells);

        char Rows[48];
        Rows[0] = 0;
        uint32_t Visible = MaxU32(1u, (uint32_t)App->Screen.Rows - 1);
        if (Clipboard->PasteRows > Visible) {
            snprintf(Rows, sizeof(Rows), "%u-%u of %u", Clipboard->PasteScroll + 1,
                     MinU32(Clipboard->PasteRows, Clipboard->PasteScroll + Visible), Clipboard->PasteRows);
        }

        uint32_t Cols = App->Screen.Cols;
        uint32_t Gap = Rows[0] ? 3 : 0;
        uint32_t Width = (uint32_t)strlen(Rows) + Gap + 18;
        if (Width + (uint32_t)strlen(Text) + 2 > Cols)
            return;

        uint32_t Col = HintCells(Cells, Cols - Width, byteview{(uint8_t*)Rows, strlen(Rows)}, Attr_Dim) + Gap;
        Col = HintCells(Cells, Col, "y"_s, Attr_Bold) + 1;
        Col = HintCells(Cells, Col, "paste"_s, Attr_Dim) + 2;
        Col = HintCells(Cells, Col, "n"_s, Attr_Bold) + 1;
        HintCells(Cells, Col, "cancel"_s, Attr_Dim);

        return;
    }

    uint32_t Index = Clipboard->PasteScroll + Row - 1;
    uint32_t At = Index < Clipboard->PasteRows ? Clipboard->PasteOffsets[Index] : Clipboard->PasteSize;
    PastePreviewLine(App, At, Cells);
}

static bool
ViewUiRow(frontend* App, uint32_t Row, decoded_cell* Cells)
{
    uint32_t Top = PanelTop(App);
    if (Row < Top)
        return false;

    if (App->Clipboard.Flags & CLIPBOARD_PASTE_CONFIRM) {
        LayoutPaste(App);
        PasteConfirmRow(App, Row, Cells);
    } else if (PickerOpen(App)) {
        PickerRow(App, Row - Top, Cells);
    } else {
        SizeRow(App, Row, Cells);
    }

    return true;
}

static void
SelectionColumns(frontend* App, uint32_t Row, uint32_t* First, uint32_t* End)
{
    *First = 0;
    *End = 0;

    viewport* Screen = &App->Screen;
    int32_t SourceRow = ViewRow(App, Row);
    if (SourceRow < 0 || SourceRow >= (int32_t)(Screen->CellRows + Screen->ExtraRow))
        return;

    if (!(Screen->Flags & VIEW_SELECTED))
        return;

    if (!AcceptInput(App))
        return;

    if (!Screen->Generation)
        return;

    uint64_t Line = ViewTop(Screen) + (uint32_t)SourceRow;
    cell_point From = SelectionFirst(Screen);
    cell_point To = SelectionLast(Screen);
    if (Line < From.Row || Line > To.Row)
        return;

    uint32_t Width = Screen->CellCols;
    if (!Screen->Wrapped[SourceRow]) {
        decoded_cell* Cells = Screen->Cells + (uint64_t)SourceRow * Screen->CellCols;
        while (Width && (Cells[Width - 1].Codepoint == ' ' || (Cells[Width - 1].Attrs & Attr_WrapPadding)))
            --Width;
    }

    *First = Line == From.Row ? From.Col : 0;
    *End = MinU32(Width, Line == To.Row ? To.Col + 1 : Screen->CellCols);
}

static void
StatusRow(frontend* App, decoded_cell* Cells)
{
    if (App->Search.Flags & SEARCH_OPEN) {
        SearchStatusRow(App, Cells);
        return;
    }

    frontend_status* Status = &App->Status;
    session_state* T = &App->SessionState;
    uint32_t First = Status->Start >= App->Screen.Cols ? Status->Start - Status->Prefix : 0;
    for (uint32_t Col = 0; Col < App->Screen.Cols; ++Col) {
        uint32_t Index = Col < Status->Prefix ? Col : First + Col;
        bool Current = Index >= Status->Start && Index < Status->End;
        decoded_cell Cell{Index < MinU32((uint32_t)Status->Size, (uint32_t)STATUS_CAPACITY) ? (uint32_t)(uint8_t)Status->Text[Index] : 32u,
                          CELL_DEFAULT_FG, Current ? CELL_STATUS_BG : CELL_STATUS_INACTIVE_BG, 0};

        if (((T->Flags & SESSION_READY) != 0) && Current && Index == Status->Start && ((T->Flags & SESSION_SYNCING) != 0)) {
            Cell.Codepoint = 0x25cf;
            Cell.Fg = CELL_SEARCH_CURRENT_OUTLINE;
        }

        Cells[Col] = Cell;
    }
}

static void
Frame(frontend* App, const char* Capture, bool Reuse, uint64_t WorkStart)
{
    viewport* S = &App->Screen;
    frontend_renderer* Renderer = &App->Renderer;

    if (!WorkStart)
        WorkStart = GetMonoTimeMicros();

    uint64_t Wake = Renderer->WakeAt && WorkStart > Renderer->WakeAt ? WorkStart - Renderer->WakeAt : 0;
    RhiLatencyFrameStart(Renderer->WakeAt, WorkStart);
    Renderer->WakeAt = 0;
    RewindAlloc(&App->Scratch);

    uint64_t WaitStart = GetMonoTimeMicros();
    rhi_cmdlist Cmd = RhiFrameBegin(&App->Scratch);
    uint64_t WaitTime = GetMonoTimeMicros() - WaitStart;
    Renderer->Cmd = Cmd;
    rhi_texture_info Info = RhiGetOutputInfo();
    if (!Info.Width) {
        RhiFrameEnd(&App->Scratch);
        return;
    }

    if (!Info.Height) {
        RhiFrameEnd(&App->Scratch);
        return;
    }

    if (Info.Width != Renderer->Width || Info.Height != Renderer->Height) {
        Resize(App, Info.Width, Info.Height);
    }

    Renderer->Flags &= ~(RENDERER_RESIZE_PENDING);

    rhi_render_target_view Color = Capture ? nullptr : RhiGetOutputView();
    if (!Color) {
        rhi_texture_info OutputInfo{};

        if (Renderer->Output.Texture)
            OutputInfo = RhiGetTextureInfo(Renderer->Output.Texture);

        if (OutputInfo.Width != Info.Width || OutputInfo.Height != Info.Height) {
            RhiDestroyTarget(&Renderer->Output);
            Renderer->Output = RhiCreateTarget("TerminalOutput", Info.Width, Info.Height, B8G8R8A8_sRGB,
                                          (rhi_texture_usage)(TextureUsage_ColorTarget | TextureUsage_TransferSrc));
        }

        Color = Renderer->Output.Color;
    }

    rhi_texture Output = RhiGetTextureFromRender(Color);

    if (Renderer->CopyStart)
        Renderer->Flags |= RENDERER_DIRTY;

    uint64_t FeedbackNow = GetMonoTimeMicros();
    if (FeedbackNow - Renderer->CopyStart >= COPY_FEEDBACK_US || !(S->Flags & VIEW_SELECTED) || !AcceptInput(App))
        Renderer->CopyStart = 0;

    bool Invalid = !(Renderer->Flags & RENDERER_CONTENT_VALID);
    Reuse = Reuse && !(Renderer->Flags & RENDERER_DIRTY) && !Invalid;
    Renderer->Flags &= ~(RENDERER_DIRTY);
    Renderer->Flags &= ~(RENDERER_REDRAW);
    Renderer->Flags &= ~(RENDERER_URGENT);
    Renderer->UrgentAt = 0;
    Renderer->PendingAt = 0;

    instance* Instances = (instance*)RhiMapBuffer(Renderer->Instances);
    uint32_t First = Reuse ? Renderer->ContentFirst : S->Cols * (S->Rows + 2) + 1;
    uint32_t Count = Reuse ? First + Renderer->ContentCount : First;
    ++Renderer->Font->Frame;
    Renderer->Font->LoadDeadline = 0;
    Renderer->Font->Loaded = false;
    Renderer->Font->LoadDeferred = false;

    float W = (float)Renderer->Font->CellWidth, H = (float)Renderer->Font->CellHeight;

    uint64_t Now = GetMonoTimeMicros();
    uint64_t Deadline = RhiGetLatencyInfo().DeadlineAt;
    if (!Reuse) {
        Renderer->Font->LoadDeadline = ((Renderer->Flags & RENDERER_LIVE_RESIZE) != 0) ? Now : Deadline;

        decoded_cell* Cells = PUSH_ALLOC_UNINITIALIZED(&App->Scratch, decoded_cell, S->Cols);
        uint32_t Panel = PanelTop(App);
        bool Dim = Panel && Panel < S->Rows;
        uint32_t DefaultBg = PaletteRgb(Renderer->Palette, CELL_DEFAULT_BG);
        uint32_t ClearRgb = Panel ? DefaultBg : PaletteRgb(Renderer->Palette, CELL_STATUS_INACTIVE_BG);
        for (uint32_t Row = 0; Row < S->Rows + 1 + (uint32_t)S->ExtraRow; ++Row) {
            bool Status = Row == 0;
            uint32_t ContentRow = Row ? Row - 1 : 0;
            bool Ui = Status;
            if (Status) {
                StatusRow(App, Cells);
            } else {
                Ui = ContentRow < S->Rows && ViewUiRow(App, ContentRow, Cells);
            }

            uint32_t RowBg = First;
            uint32_t RowGlyph = Count;
            uint32_t LastBackground = 0;
            uint32_t SelectionFirstCol = 0;
            uint32_t SelectionEndCol = 0;
            if (!Status)
                SelectionColumns(App, ContentRow, &SelectionFirstCol, &SelectionEndCol);

            for (uint32_t Col = 0; Col < S->Cols; ++Col) {
                uint32_t RenderCol = Col + 1;
                decoded_cell Cell = Ui ? Cells[Col] : ViewScreenCell(App, Col, ContentRow);
                uint32_t Fg = Cell.Fg, Bg = Cell.Bg;

                if (Cell.Attrs & Attr_Reverse) {
                    uint32_t Temp = Fg;
                    Fg = Bg;
                    Bg = Temp;
                }

                if (Col >= SelectionFirstCol && Col < SelectionEndCol) {
                    Bg = Renderer->CopyStart ? CELL_DEFAULT_FG : CELL_SELECTION_BG;
                    Fg = Renderer->CopyStart ? CELL_DEFAULT_BG : CELL_DEFAULT_FG;
                }

                Fg = PaletteRgb(Renderer->Palette, Fg);
                Bg = PaletteRgb(Renderer->Palette, Bg);
                if (Dim && !Ui) {
                    Fg = MixRgb(Fg, DefaultBg, UI_DIM_WEIGHT);
                    Bg = MixRgb(Bg, DefaultBg, UI_DIM_WEIGHT);
                }

                if (Bg != ClearRgb) {
                    if (Col && Bg == LastBackground) {
                        Instances[First].Glyph += 1u << 16;
                    } else {
                        Instance(Instances + --First, RenderCol, Row, 1u << 16, Bg);
                        if (Ui)
                            Instances[First].Cell += DRAW_CELL_FIXED;
                    }
                }

                LastBackground = Bg;
                uint32_t Begin = Count;
                Count += CellInstances(Renderer->Font, &App->Scratch, Instances + Count,
                                               RenderCol, Row, Cell, Fg);
                if (Ui) {
                    for (uint32_t i = Begin; i < Count; ++i)
                        Instances[i].Cell += DRAW_CELL_FIXED;
                }
            }

            RedrawRow(App, Instances, Row, First, RowBg, RowGlyph, Count);
        }

        uint32_t RowsFirst = First;
        uint32_t RowsEnd = Count;
        uint32_t Rule = MixRgb(DefaultBg, PaletteRgb(Renderer->Palette, CELL_DEFAULT_FG), UI_RULE_WEIGHT);
        uint32_t Thickness = MinU32((uint32_t)255, UiPixels(Renderer, 1));
        Count += RuleInstance(Instances + Count, 0, Thickness | 256, Rule);
        if (Dim)
            Count += RuleInstance(Instances + Count, Panel + 1, Thickness, Rule);

        if (App->Clipboard.Flags & CLIPBOARD_PASTE_CONFIRM) {
            RuleInstance(Instances + --First, 1, 255, PaletteRgb(Renderer->Palette, CELL_STATUS_BG));
            Count += RuleInstance(Instances + Count, 1, Thickness | 256, Rule);
        }

        RedrawRules(App, Instances, First, RowsFirst, RowsEnd, Count);
    }

    if (Renderer->Font->LoadDeferred)
        Renderer->Flags |= RENDERER_DIRTY;

    Renderer->Font->LoadDeadline = 0;
    Renderer->ContentFirst = First;
    Renderer->ContentCount = Count - First;
    Renderer->Flags |= RENDERER_CONTENT_VALID;

    SET_FLAG(Renderer->Flags, RENDERER_CURSOR_DRAWN, CursorVisible(App, GetMonoTimeMicros()));
    instance Cursor{};
    if (Renderer->Flags & RENDERER_CURSOR_DRAWN) {
        uint32_t Type = (uint32_t)S->CursorStyle >= 4   ? Instance_CursorBar
                        : (uint32_t)S->CursorStyle >= 2 ? Instance_CursorUnderline
                                                        : Instance_CursorBlock;

        Instance(&Cursor, MinI32(S->CursorCol, S->Cols - 1) + 1, MinI32(S->CursorRow, S->Rows - 1) + 1, Type << 12,
                 PaletteRgb(Renderer->Palette, CELL_DEFAULT_FG) | DRAW_COLOR_CURSOR);
        Instances[Count++] = Cursor;
    }

    scrollbar Bar = Scrollbar(App);
    uint32_t ScrollbarFirst = Count;
    instance BarInstances[SEARCH_OVERVIEW_BINS * 2 + 4];
    uint32_t BarCount = 0;
    if (AcceptInput(App) && !(S->Flags & VIEW_IN_ALT_SCREEN))
        ScrollbarInstances(App, &Bar, BarInstances, &BarCount);

    bool BarChanged = !Reuse || Renderer->ScrollbarFirst != ScrollbarFirst || Renderer->ScrollbarCount != BarCount ||
                      memcmp(Instances + ScrollbarFirst, BarInstances, BarCount * sizeof(instance));
    if (BarChanged)
        memcpy(Instances + Count, BarInstances, BarCount * sizeof(instance));

    Count += BarCount;
    Renderer->ScrollbarFirst = ScrollbarFirst;
    Renderer->ScrollbarCount = BarCount;

    DASSERT(Count <= Renderer->InstanceCapacity);

    uint32_t FirstWritten = Reuse ? First + Renderer->ContentCount : First;
    if (Reuse && !(Renderer->Flags & RENDERER_CURSOR_DRAWN))
        FirstWritten = BarChanged ? ScrollbarFirst : Count;

    uint32_t InstanceBytes = (Count - FirstWritten) * sizeof(instance);
    RhiUnmapBuffer(Renderer->Instances);

    if (InstanceBytes)
        RhiBufferMarkWritten(Renderer->Instances, FirstWritten * sizeof(instance), InstanceBytes);

    FontUpload(Renderer->Font, Cmd);

    RhiCmdTransitionBuffer(Cmd, Renderer->Instances, BufferState_Vertex);
    RhiCmdTransitionTexture(Cmd, Output, TextureState_ColorTarget);

    float Scale = Renderer->UiScale / 100.0f;
    redraw_frame Redraw{Color,
                        draw{float2{(float)Info.Width, (float)Info.Height},
                             float2{W, H},
                             RhiGetSampledTextureIndex(Renderer->Font->View),
                             RhiGetSamplerIndex(Renderer->Font->Sampler),
                             RhiGetSampledTextureIndex(Renderer->Font->ColorView),
                             RhiGetSampledTextureIndex(Renderer->Font->GlyphView),
                             (float)Renderer->Font->Baseline,
                             ContentPadding(Renderer),
                             ScrollOffset(App), (float)S->Rows},
                        scrollbar_draw{float2{(float)Info.Width, (float)Info.Height},
                                       float2{(float)Bar.TrackLeft, (float)Bar.Top},
                                       float2{(float)Bar.TrackWidth, (float)Bar.Height},
                                       (float)MinF32((float)Bar.Width - 2 * Scale, Bar.TrackWidth + 8 * Scale), (float)Scale},
                        PanelTop(App) ? Renderer->ClearColor : Renderer->SheetColor,
                        Cursor,
                        BarInstances,
                        BarCount,
                        First,
                        ScrollbarFirst,
                        Count,
                        Info.Width,
                        Info.Height,
                        (Renderer->Flags & RENDERER_CURSOR_DRAWN) != 0,
                        Invalid};

    RedrawPass(App, Cmd, &Redraw);
    Renderer->Flags |= RENDERER_OUTPUT_VALID;
#if !defined(NDEBUG) || defined(NYLA_INSTRUMENTED)
    rhi_buffer Readback = nullptr;

    if (Capture) {
        Readback = RhiCreateBuffer("TerminalCapture", RhiGetTextureCopyBufferSize(Info.Format, Info.Width, Info.Height),
                                   BufferUsage_CopyDst, MemoryUsage_GpuToCpu);

        RhiCmdTransitionTexture(Cmd, Output, TextureState_TransferSrc);
        RhiCmdCopyTextureToBuffer(Cmd, Output, Readback, 0);
    }

#endif
    RhiCmdPresent(Cmd, Output);
    uint64_t SubmitStart = GetMonoTimeMicros();
    RhiFrameEnd(&App->Scratch);
    uint64_t Next = RhiLatencyStartAt(GetMonoTimeMicros());
    if (Next)
        Renderer->NextFrame = Next;

    FrameMetricsRecord(WaitStart + WaitTime, WorkStart, SubmitStart, Wake, WaitTime, Deadline, RedrawCoverage(App), Reuse,
                       Renderer->Font->LoadDeferred);
#if !defined(NDEBUG) || defined(NYLA_INSTRUMENTED)
    if (Readback) {
        RhiWaitCmdList(Cmd);

        image_view Image{RhiMapBuffer(Readback), Info.Width, Info.Height,
                         RhiGetTextureCopyRowPitch(Info.Format, Info.Width), ImageFormat_BGRA8};

        uint32_t Bright = 0;

        for (uint32_t Y = 0; Y < Info.Height; ++Y) {
            for (uint32_t X = 0; X < Info.Width; ++X) {
                const uint8_t* P = Image.Pixels + Y * Image.RowPitch + X * 4;
                Bright += P[0] > 100 || P[1] > 100 || P[2] > 100;
            }
        }

        DASSERT(Bright > 100, "Terminal glyphs did not reach the GPU");

        bool Written = DebugWriteBmp(Capture, &Image);
        DASSERT(Written);

        RhiUnmapBuffer(Readback);
        RhiDestroyBuffer(Readback);
    }

#endif
}

static void
Init(frontend* App)
{
    frontend_renderer* Renderer = &App->Renderer;
    FrameMetricsOpen();

    uint32_t Palette[CELL_COLOR_COUNT];
    InitPalette(Palette);
    SetPalette(App, 0, (uint8_t*)Palette);

    ResizeView(App, 100, 30);

    rhi_init_desc Config{};
    Config.EnableRayTracing = false;
    RedrawInit(App, &Config);
#if defined(NDEBUG) && !defined(NYLA_INSTRUMENTED)
    Config.DirectOutputOnly = true;
#endif
    Config.Limits.CmdListsCount = 1;
    Config.Limits.BuffersCount = 24;
    Config.Limits.ConstantBufferViewsCount = 4;
    Config.Limits.TexturesCount = 20;
    Config.Limits.DepthStencilViewsCount = 1;
    Config.Limits.RenderTargetViewsCount = 4;
    Config.Limits.SampledTextureViewsCount = 16;
    Config.Limits.SamplersCount = 6;
    Config.Limits.ShadersCount = 8;
    Config.Limits.GraphicsPipelinesCount = 4;
    Config.Limits.ComputePipelinesCount = 1;
    Config.Limits.AccelerationStructuresCount = 1;
    Config.Limits.MaxDrawCount = 96;
    Config.Limits.MaxPassCount = 4;
    Config.Limits.FrameConstantSize = 64;
    Config.Limits.PassConstantSize = 64;
    Config.Limits.DrawConstantSize = 80;
    RhiBootstrap(&App->Scratch, &Config);
    RhiSetLowLatency(true);

    rhi_capabilities Capabilities = RhiGetCapabilities();
    DASSERT(!(Capabilities.Flags & Capability_RayQuery));

    Renderer->Rendering = ReadChoice(App->BackendPicker.Store, "rendering", FontLcdNames, COUNT(FontLcdNames));
    Renderer->Scaling = ReadChoice(App->BackendPicker.Store, "scale", ScaleNames, COUNT(ScaleNames));

    uint32_t Preferred = ReadChoice(App->BackendPicker.Store, "font", FontNames + 1, COUNT(FontNames) - 1);
    ScanFonts(Renderer, &App->Scratch);

    uint32_t Scale = 0;
    bool Found = false;
    for (uint32_t Pass = 0; !Found && Pass <= COUNT(FontNames); ++Pass) {
        Renderer->Family = Pass ? Pass - 1 : Preferred;
        if (Pass && Renderer->Family == Preferred)
            continue;

        while (!Found && ResolveFont(Renderer, Renderer->Family, Renderer->Rendering, Renderer->Scaling, &Scale, &Renderer->LcdOrder)) {
            Found = OpenFont(Renderer->Font, &App->Scratch, Renderer->Family, 96 * Scale / 100, Renderer->LcdOrder);
            if (!Found)
                Renderer->FontAvailable[Renderer->Family] &= (uint8_t)~FONT_AVAILABLE(ScaleIndex(Scale), Renderer->LcdOrder != FONT_LCD_NONE);
        }
    }

    ASSERT_ALWAYS(Found, "No usable font packs. Install nyla-font-go-mono or copy its share/ directory next to bin/. "
                         "Packages at https://dist.ihorzash.com/pkgs/nyla-font-go-mono/");
    Renderer->UiScale = Scale;
    FontInit(Renderer->Font, &App->Scratch);
    FontGlyph(Renderer->Font, &App->Scratch, '?', 0);
    Renderer->CellVertex = RhiCreateShader(Shader_Vertex, byteview{(uint8_t*)CellVertexCode, sizeof(CellVertexCode)});
    CreateCellPipeline(App);

    rhi_vertex_binding_desc Binding{0, sizeof(instance), PerInstance};
    rhi_vertex_attribute_desc Attributes[] = {
        rhi_vertex_attribute_desc{0, "POSITION"_s, R32G32B32Uint, offsetof(instance, Cell)},
    };

    rhi_texture_format Format = B8G8R8A8_sRGB;
    rhi_shader ScrollbarVertex = RhiCreateShader(Shader_Vertex, byteview{(uint8_t*)ScrollbarVertexCode, sizeof(ScrollbarVertexCode)});
    rhi_shader ScrollbarPixel = RhiCreateShader(Shader_Pixel, byteview{(uint8_t*)ScrollbarPixelCode, sizeof(ScrollbarPixelCode)});
    Renderer->ScrollbarPipeline = RhiCreateGraphicsPipeline(
        &App->Scratch, "Scrollbar", ScrollbarVertex, ScrollbarPixel, &Binding, 1, Attributes, COUNT(Attributes), &Format, 1,
        (rhi_pipeline_flags)0, TextureFormatNone);
}

static void
FontChanged(frontend* App)
{
    frontend_renderer* Renderer = &App->Renderer;
    Renderer->Flags &= ~(RENDERER_CONTENT_VALID);
    Renderer->Flags |= RENDERER_DIRTY;

    App->Screen.Flags &= ~(VIEW_SELECTED | VIEW_SELECTING | VIEW_SCROLLBAR_PRESSED | VIEW_SCROLLBAR_DRAGGING);
    App->Input.Flags &= ~INPUT_MOUSE_MASK;
    SetScrollRows(&App->Screen, App->Screen.Scroll);
    App->Search.Padding = 0;
    App->Search.Recenter = 0;

    Resize(App, Renderer->Width, Renderer->Height);
}

static uint32_t
FontZoom(frontend_renderer* Renderer)
{
    for (uint32_t i = 0; i < COUNT(Renderer->Fonts); ++i) {
        if (Renderer->Fonts[i] == Renderer->Font)
            return i;
    }

    DASSERT(false);
    return 0;
}

static uint32_t
ZoomIndex(uint32_t Scale)
{
    for (uint32_t i = 0; i < FONT_ZOOM_COUNT; ++i) {
        if (ZoomValues[i] == Scale)
            return i;
    }

    DASSERT(false);
    return FONT_ZOOM_NORMAL;
}

static bool
SetFontScale(frontend* App, uint32_t Scale)
{
    frontend_renderer* Renderer = &App->Renderer;
    text_font** Slot = Renderer->Fonts + ZoomIndex(Scale);
    if (*Slot == Renderer->Font)
        return true;

    if (!*Slot)
        *Slot = PUSH_ALLOC(&PermanentAlloc, text_font, 1);

    text_font* Font = *Slot;
    if (!Font->Pack.Data && !LoadFont(App, Font, Scale))
        return false;

    Renderer->Font = Font;
    FontChanged(App);

    return true;
}

static bool
ReloadFonts(frontend* App, uint32_t UiScale, uint32_t LcdOrder, uint32_t Family)
{
    frontend_renderer* Renderer = &App->Renderer;
    if (UiScale == Renderer->UiScale && LcdOrder == Renderer->LcdOrder && Family == Renderer->Family)
        return true;

    uint32_t Zoom = ZoomValues[FontZoom(Renderer)];
    char Name[64];
    snprintf(Name, sizeof(Name), "%s-11pt", FontNames[Family]);
    glyph_pack Pack{};
    glyph_pack Fallback{};
    uint32_t Dpi = 96 * UiScale * Zoom / 10000;
    if (!FontPacksOpen(&App->Scratch, &Pack, &Fallback, Name, Dpi, LcdOrder)) {
        Zoom = 100;
        Dpi = 96 * UiScale / 100;
        if (!FontPacksOpen(&App->Scratch, &Pack, &Fallback, Name, Dpi, LcdOrder))
            return false;
    }

    if (Renderer->Cmd)
        RhiWaitCmdList(Renderer->Cmd);

    for (uint32_t i = 0; i < COUNT(Renderer->Fonts); ++i) {
        if (Renderer->Fonts[i])
            FontRelease(Renderer->Fonts[i]);
    }

    Renderer->Font = Renderer->Fonts[ZoomIndex(Zoom)];
    Renderer->Font->Pack = Pack;
    Renderer->Font->FallbackPack = Fallback;
    FontMetrics(Renderer->Font, LcdOrder, Dpi);
    if (!LcdOrder != !Renderer->LcdOrder) {
        RhiDestroyGraphicsPipeline(Renderer->Pipeline);
        RhiDestroyShader(Renderer->CellPixel);
        Renderer->LcdOrder = LcdOrder;
        CreateCellPipeline(App);
    }

    Renderer->UiScale = UiScale;
    Renderer->LcdOrder = LcdOrder;
    Renderer->Family = Family;
    FontInit(Renderer->Font, &App->Scratch);
    FontChanged(App);

    return true;
}

static bool
SetFamily(frontend* App, uint32_t Family)
{
    DASSERT(Family < COUNT(FontNames));
    frontend_renderer* Renderer = &App->Renderer;
    if (Family == Renderer->Family)
        return true;

    uint32_t UiScale = 0;
    uint32_t LcdOrder = 0;
    if (!ResolveFont(Renderer, Family, Renderer->Rendering, Renderer->Scaling, &UiScale, &LcdOrder))
        return false;

    if (!ReloadFonts(App, UiScale, LcdOrder, Family))
        return false;

    return SaveSetting(App->BackendPicker.Store, "font", Family ? FontNames[Family] : nullptr);
}

static bool
SetRendering(frontend* App, uint32_t Rendering)
{
    DASSERT(Rendering <= COUNT(FontLcdNames));
    frontend_renderer* Renderer = &App->Renderer;
    uint32_t UiScale = 0;
    uint32_t LcdOrder = 0;
    if (!ResolveFont(Renderer, Renderer->Family, Rendering, Renderer->Scaling, &UiScale, &LcdOrder))
        return false;

    if (Rendering == Renderer->Rendering && UiScale == Renderer->UiScale && LcdOrder == Renderer->LcdOrder)
        return true;

    if (!ReloadFonts(App, UiScale, LcdOrder, Renderer->Family))
        return false;

    Renderer->Rendering = Rendering;

    return SaveSetting(App->BackendPicker.Store, "rendering", Rendering ? FontLcdNames[Rendering - 1] : nullptr);
}

static bool
SetScaling(frontend* App, uint32_t Scaling)
{
    DASSERT(Scaling <= COUNT(ScaleNames));
    frontend_renderer* Renderer = &App->Renderer;
    uint32_t UiScale = 0;
    uint32_t LcdOrder = 0;
    if (!ResolveFont(Renderer, Renderer->Family, Renderer->Rendering, Scaling, &UiScale, &LcdOrder))
        return false;

    if (Scaling == Renderer->Scaling && UiScale == Renderer->UiScale && LcdOrder == Renderer->LcdOrder)
        return true;

    if (!ReloadFonts(App, UiScale, LcdOrder, Renderer->Family))
        return false;

    Renderer->Scaling = Scaling;

    return SaveSetting(App->BackendPicker.Store, "scale", Scaling ? ScaleNames[Scaling - 1] : nullptr);
}

static uint64_t
FrameDeadline(frontend* App, uint64_t Now)
{
    frontend_renderer* Renderer = &App->Renderer;
    if (Renderer->Flags & RENDERER_HIDDEN)
        return UINT64_MAX;

    uint64_t Deadline = UINT64_MAX;
    bool CursorChanged = ((Renderer->Flags & RENDERER_CURSOR_DRAWN) != 0) != CursorVisible(App, Now);

    if (CursorChanged || ((Renderer->Flags & RENDERER_DIRTY) != 0) || ((Renderer->Flags & RENDERER_REDRAW) != 0)) {
        if (!Renderer->PendingAt)
            Renderer->PendingAt = Now;

        if (CursorChanged || ((Renderer->Flags & RENDERER_URGENT) != 0)) {
            if (!Renderer->UrgentAt)
                Renderer->UrgentAt = Now;

            uint64_t Settle = Renderer->UrgentAt + RENDER_SETTLE_US;
            uint64_t Start = RhiLatencyStartAt(Renderer->UrgentAt);
            Deadline = Start ? MinU64(Start, Settle) : Settle;
        } else if (Renderer->NextFrame > Renderer->PendingAt) {
            Deadline = Renderer->NextFrame;
        } else {
            uint64_t Start = RhiLatencyStartAt(Renderer->PendingAt);
            Deadline = Start ? Start : Renderer->PendingAt;
        }
    } else {
        Renderer->UrgentAt = 0;
        Renderer->PendingAt = 0;
    }

    if (Renderer->CopyStart)
        Deadline = MinU64(Deadline, MaxU64(Renderer->NextFrame, Renderer->CopyStart + COPY_FEEDBACK_US));

    if (Renderer->Flags & RENDERER_LIVE_RESIZE)
        return MaxU64(Deadline, Renderer->NextFrame);

    if (AcceptInput(App) && !App->Screen.Scroll && ((App->Screen.Flags & VIEW_CURSOR_VISIBLE) != 0) &&
        !((uint32_t)App->Screen.CursorStyle % 2))
        Deadline = MinU64(Deadline, Now + 600000 - (Now - Renderer->CursorBlinkStart) % 600000);

    return Deadline;
}
