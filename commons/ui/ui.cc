#define UI_MAX_CLIP_DEPTH 16
#define UI_MAX_ID_DEPTH 32
#define UI_MAX_SCROLL 24
#define UI_MAX_SCROLL_DEPTH 8
#define UI_MAX_INPUT 16
#define UI_MAX_VALUE 32
#define UI_MAX_POPUP 32
#define UI_MAX_WINDOW 16
#define UI_MAX_WINDOW_DEPTH 8
#define UI_MAX_CHUNK 16
#define UI_MAX_NAV 512
#define UI_DEFAULT_ITEM_WIDTH 220.0f

struct ui_rect
{
    float X, Y, W, H;
};

struct ui_vertex
{
    float2   Position;
    float2   UV;
    uint32_t Color;
    float4   Rect;
    float4   Shape;
};

struct ui_draw_constant
{
    float4x4 Projection;
    uint32_t TextureIndex;
    uint32_t SamplerIndex;
    float2   Pad;
};

enum ui_mouse_button
{
    UiMouse_Left = 0,
    UiMouse_Right,
    UiMouse_Middle,
    UiMouse_Count,
};

enum ui_text_input_flags
{
    UiInput_None = 0,
    UiInput_ReadOnly = 1 << 0,
    UiInput_Password = 1 << 1,
    UiInput_AutoSelectAll = 1 << 2,
    UiInput_EnterReturnsTrue = 1 << 3,
    UiInput_CharsUppercase = 1 << 4,
};

enum ui_selectable_flags
{
    UiSelectable_None = 0,
    UiSelectable_DontClosePopups = 1 << 0,
    UiSelectable_SpanAllColumns = 1 << 1,
    UiSelectable_AllowDoubleClick = 1 << 2,
    UiSelectable_Disabled = 1 << 3,
};

enum ui_slider_flags
{
    UiSlider_None = 0,
    UiSlider_AlwaysClamp = 1 << 0,
};

enum ui_combo_flags
{
    UiCombo_None = 0,
    UiCombo_PopupAlignLeft = 1 << 0,
};

enum ui_window_flags
{
    UiWindow_None = 0,
    UiWindow_NoTitleBar = 1 << 0,
    UiWindow_NoResize = 1 << 1,
    UiWindow_NoMove = 1 << 2,
    UiWindow_NoCollapse = 1 << 3,
    UiWindow_NoScrollbar = 1 << 4,
    UiWindow_AlwaysAutoResize = 1 << 5,
    UiWindow_NoBringToFrontOnFocus = 1 << 6,
    UiWindow_NoClose = 1 << 7,
    UiWindow_MenuBar = 1 << 8,
};

enum ui_popup_flags
{
    UiPopup_None = 0,
    UiPopup_Modal = 1 << 0,
};

struct ui_layout
{
    float2 ContentMin;
    float2 ContentMax;
    float2 MaxPos;
    float  LineStartX;
    float  LineTop;
    float  LineHeight;
    float  Indent;
    bool   SameLinePending;
};

struct ui_layout_saved
{
    ui_layout Layout;
    float2    Cursor;
    float2    ItemMin;
    float2    ItemMax;
    float     LastItemWidth;
    uint32_t  LastItemId;
    uint32_t  LastId;
};

struct ui_group_saved
{
    ui_layout_saved Saved;
    float2          GroupMin;
    float2          GroupMax;
};

struct ui_key
{
    uint32_t Id;
    int32_t  LastFrame;
};

struct ui_scroll
{
    float Offset;
    float ContentHeight;
};

struct ui_scroll_frame
{
    ui_scroll* Scroll;
    uint32_t   Id;
    float      StartY;
    ui_rect    Rect;
    float      ContentHeight;
};

struct ui_input_state
{
    int32_t  Cursor;
    int32_t  Anchor;
    float    ScrollX;
    bool     JustDeactivated;
    char     Text[64];
};

struct ui_value_state
{
    int32_t  Value;
    bool     Fresh;
};

struct ui_popup_state
{
    bool     Open;
    int32_t  OpenedFrame;
    float2   Pos;
    float2   Size;
    int32_t  Order;
};

struct ui_window_state
{
    float2   Pos;
    float2   Size;
    bool     Open;
    bool     Collapsed;
    bool     PositionSet;
    int32_t  Order;
};

struct ui_float
{
    float2   Pos;
    float2   Size;
    float2   ContentOrigin;
    float    TitleHeight;
    bool     Skip;
    bool     Collapsed;
    bool     AutoSize;
    bool     Dragging;
    bool     IdPushed;
    bool     Tooltip;
    int32_t  Layer;
    int32_t  Order;
    int32_t  PopupIndex;
    int32_t  WindowIndex;
    uint32_t BackgroundBase;
    uint32_t BorderBase;
    uint32_t TitleBase;
};

struct ui_chunk
{
    uint32_t Begin;
    uint32_t End;
    int32_t  Layer;
    int32_t  Order;
};

#define UI_MAX_TREE_DEPTH 16
#define UI_MAX_TABLE 8
#define UI_MAX_TABLE_COLUMNS 16
#define UI_MAX_COLUMNS 16

struct ui_tree_frame
{
    bool Open;
};

struct ui_table_state
{
    int32_t  Columns;
    int32_t  CurrentColumn;
    int32_t  Row;
    float    ColumnX[UI_MAX_TABLE_COLUMNS];
    float    ColumnW[UI_MAX_TABLE_COLUMNS];
    float    SetupW[UI_MAX_TABLE_COLUMNS];
    int32_t  SetupCount;
    float    StartX;
    float    StartY;
    float    Width;
    float    RowY;
    float    RowHeight;
    bool     Borders;
    bool     BorderV;
    bool     BorderH;
    bool     RowBg;
    bool     HeaderRow;
    bool     OuterBorder;
};

struct ui_columns_state
{
    int32_t Count;
    int32_t Current;
    float   StartX;
    float   StartY;
    float   Width;
    float   MaxY;
    float   SavedContentMinX;
    float   SavedContentMaxX;
    float   SavedLineStartX;
    bool    Border;
    int32_t LastFrame;
};

struct ui_context
{
    alloc         Scratch;
    ui_font       Font;
    ui_style      Style;
    ui_font_glyph DefaultGlyphs[UI_FONT_GLYPH_COUNT];

    uint32_t PhysicalWidth;
    uint32_t PhysicalHeight;
    float    Scale;
    float2   Origin;

    float2 Mouse;

    key      KeyQueue[64];
    uint32_t KeyQueueCount;

    float2  NavInput;
    int32_t NavLastMove;

    uint32_t       HotId;
    uint32_t       ActiveId;
    uint32_t       LastId;
    uint32_t       LastItemId;
    uint32_t       NavId;
    uint32_t       IdStack[UI_MAX_ID_DEPTH];
    uint32_t       IdStackCount;
    int32_t        DisabledDepth;
    float          WrapPos;
    float          WrapStack[UI_MAX_CLIP_DEPTH];
    int32_t        WrapDepth;
    float          ItemWidthStack[8];
    int32_t        ItemWidthDepth;
    int32_t        GroupDepth;
    float2         GroupMin;
    float2         GroupMax;
    ui_group_saved GroupStack[UI_MAX_CLIP_DEPTH];

    uint32_t NavOrder[UI_MAX_NAV];
    uint32_t NavOrderCount;
    uint32_t PrevNavOrder[UI_MAX_NAV];
    uint32_t PrevNavOrderCount;

    ui_layout       Layout;
    ui_layout_saved LayoutStack[UI_MAX_CLIP_DEPTH];
    uint32_t        LayoutDepth;
    float2          ItemMin;
    float2          ItemMax;
    float           LastItemWidth;
    float           NextItemWidth;

    float2  Cursor;
    ui_rect Panel;
    float   PanelPadding;
    float   ItemSpacing;

    ui_rect  Clip;
    ui_rect  ClipStack[UI_MAX_CLIP_DEPTH];
    uint32_t ClipDepth;

    int32_t Wheel;

    ui_key          ScrollKeys[UI_MAX_SCROLL];
    ui_scroll       Scrolls[UI_MAX_SCROLL];
    uint32_t        ScrollsCount;
    ui_scroll_frame ScrollStack[UI_MAX_SCROLL_DEPTH];
    uint32_t        ScrollDepth;
    double          ScrollGrab;
    float           DragStartX;
    float           DragStartValue;
    int32_t         DragStartInt;

    ui_key         InputKeys[UI_MAX_INPUT];
    ui_input_state Inputs[UI_MAX_INPUT];
    uint32_t       InputsCount;
    ui_key         ValueKeys[UI_MAX_VALUE];
    ui_value_state Values[UI_MAX_VALUE];
    uint32_t       ValuesCount;
    int32_t        FrameCount;

    ui_chunk Chunks[UI_MAX_CHUNK];
    uint32_t ChunksCount;
    uint32_t ChunkStack[UI_MAX_CHUNK];
    uint32_t ChunkDepth;

    int32_t TreeDepth;

    ui_key          TableKeys[UI_MAX_TABLE];
    ui_table_state  Tables[UI_MAX_TABLE];
    uint32_t        TablesCount;
    ui_table_state* CurrentTable;
    ui_table_state* TableSave[UI_MAX_TABLE];
    int32_t         TableDepth;

    ui_columns_state Columns[UI_MAX_COLUMNS];
    uint32_t         ColumnsCount;
    int32_t          ColumnsDepth;

    ui_key          PopupKeys[UI_MAX_POPUP];
    ui_popup_state  Popups[UI_MAX_POPUP];
    uint32_t        PopupsCount;
    ui_key          WindowKeys[UI_MAX_WINDOW];
    ui_window_state Windows[UI_MAX_WINDOW];
    uint32_t        WindowsCount;
    ui_float        Floats[UI_MAX_WINDOW_DEPTH];
    uint32_t        FloatDepth;
    int32_t         NextOrder;
    float2          NextPopupPos;
    uint32_t        TabBarStateId;
    int32_t         TabIndex;
    int32_t         MenuIndex;
    float           TabRowY;
    float2          DragOffset;
    float2          NextPopupSize;
    float2          NextWindowPos;
    float2          NextWindowSize;

    uint32_t   MaxVertices;
    uint32_t   MaxIndices;
    uint32_t   VertexCount;
    ui_vertex* Vertices;
    uint32_t*  Indices;
    uint32_t*  IndexScratch;
    uint32_t   IndexCount;

    float WhiteU;
    float WhiteV;

    rhi_buffer               VertexBuffer;
    rhi_buffer               IndexBuffer;
    rhi_texture_upload       AtlasUpload;
    rhi_texture              AtlasTexture;
    rhi_sampled_texture_view AtlasView;
    rhi_sampler              Sampler;
    rhi_shader               VertexShader;
    rhi_shader               PixelShader;
    rhi_graphics_pipeline    Pipeline;
    uint32_t                 AtlasIndex;
    uint32_t                 SamplerIndex;
    ui_draw_constant         Draw;

    char    TooltipText[256];
    int32_t TooltipFrame;

    bool          MouseDown[UiMouse_Count];
    bool          MousePressed[UiMouse_Count];
    bool          MouseReleased[UiMouse_Count];
    bool          Keys[KEY_COUNT];
    bool          KeyPressed[KEY_COUNT];
    bool          WantsKeyboard;
    bool          WantsMouse;
    bool          NavAccept;
    bool          NavCancel;
    bool          NavWasActive;
    bool          NextItemOpenSet;
    bool          NextItemOpen;
    bool          AlignTextBaseline;
    bool          NavFocusNext;
    ui_tree_frame TreeStack[UI_MAX_TREE_DEPTH];
    bool          NextPopupPosSet;
    bool          InTabBar;
    bool          InMenuBar;
    bool          NextPopupSizeSet;
    bool          NextWindowPosSet;
    bool          NextWindowSizeSet;
    bool          AtlasUploaded;
    bool          TooltipPending;
    bool          FrameActive;
};

static uint32_t
UiAlpha(uint32_t Color, float A)
{
    return (Color & 0x00FFFFFFu) | ((uint32_t)CLAMP(A * 255.0f + 0.5f, 0.0f, 255.0f) << 24);
}

static uint32_t
UiHash(const char* Text)
{
    uint32_t Hash = 2166136261u;

    while (*Text) {
        Hash ^= (uint8_t)*Text++;
        Hash *= 16777619u;
    }

    return Hash | 0x80000000u;
}

static uint32_t
UiHashInt(int32_t Value)
{
    uint32_t Hash = (uint32_t)Value;

    Hash ^= Hash >> 16;
    Hash *= 0x7FEB352Du;
    Hash ^= Hash >> 15;
    Hash *= 0x846CA68Bu;
    Hash ^= Hash >> 16;

    return Hash | 0x80000000u;
}

static void
UiInit(ui_context* Ui, uint32_t MaxQuads)
{
    DASSERT(MaxQuads);

    memset(Ui, 0, sizeof(*Ui));
    Ui->MaxVertices = MaxQuads * 4;
    Ui->MaxIndices = MaxQuads * 6;

    uint64_t Arrays = (uint64_t)Ui->MaxVertices * sizeof(ui_vertex) + (uint64_t)Ui->MaxIndices * sizeof(uint32_t) * 2;
    Ui->Scratch = AllocAlloc(ALIGN_UP(Arrays, MEMPAGE_SIZE) + (1 << 20));
    Ui->Vertices = PUSH_ALLOC(&Ui->Scratch, ui_vertex, Ui->MaxVertices);
    Ui->Indices = PUSH_ALLOC(&Ui->Scratch, uint32_t, Ui->MaxIndices);
    Ui->IndexScratch = PUSH_ALLOC(&Ui->Scratch, uint32_t, Ui->MaxIndices);
    UiStyleDefault(&Ui->Style);
    Ui->Font = UiBuildDefaultFont(Ui->DefaultGlyphs);
    Ui->Scale = 1.0f;
    Ui->PanelPadding = Ui->Style.PanelPadding;
    Ui->ItemSpacing = Ui->Style.ItemSpacing;
    Ui->WhiteU =
        ((float)(UI_FONT_GLYPH_COUNT * UI_FONT_CELL_W) + (float)UI_FONT_CELL_W * 0.5f) / (float)UI_FONT_ATLAS_W;

    Ui->WhiteV = 0.5f;
}

static void
UiPushIdStr(ui_context* Ui, const char* Text)
{
    DASSERT(Ui->IdStackCount < UI_MAX_ID_DEPTH, "ui id stack overflow");

    Ui->IdStack[Ui->IdStackCount] = (Ui->IdStack[Ui->IdStackCount - 1] ^ UiHash(Text)) | 0x80000000u;
    Ui->IdStackCount++;
}

static void
UiPushIdInt(ui_context* Ui, int32_t Value)
{
    DASSERT(Ui->IdStackCount < UI_MAX_ID_DEPTH, "ui id stack overflow");

    Ui->IdStack[Ui->IdStackCount] = (Ui->IdStack[Ui->IdStackCount - 1] ^ UiHashInt(Value)) | 0x80000000u;
    Ui->IdStackCount++;
}

static void
UiPopId(ui_context* Ui)
{
    DASSERT(Ui->IdStackCount > 1, "ui id stack underflow");

    Ui->IdStackCount--;
}

static uint32_t
UiGetId(ui_context* Ui, const char* Text)
{
    return (Ui->IdStack[Ui->IdStackCount - 1] ^ UiHash(Text)) | 0x80000000u;
}

static uint32_t
UiGetIdInt(ui_context* Ui, int32_t Value)
{
    return (Ui->IdStack[Ui->IdStackCount - 1] ^ UiHashInt(Value)) | 0x80000000u;
}

static ui_rect
UiRectMinMax(float2 Min, float2 Max)
{
    return ui_rect{Min.x, Min.y, Max.x - Min.x, Max.y - Min.y};
}

static void
UiSetFont(ui_context* Ui, ui_font* Font)
{
    DASSERT(!Ui->FrameActive, "change fonts between frames");

    if (!Font) {
        Ui->Font = UiBuildDefaultFont(Ui->DefaultGlyphs);
        return;
    }

    if (Font->Load) {
        DASSERT(Font->CellAdvance > 0 && Font->LineHeight > 0);
        Ui->Font = *Font;
        return;
    }

    DASSERT(Font->Glyphs && Font->GlyphCount && Font->FirstGlyph < 256);
    DASSERT(Font->GlyphCount <= 256 - Font->FirstGlyph && Font->FallbackGlyph < Font->GlyphCount);
    DASSERT(Font->Mode == UiFont_Sdf || Font->Mode == UiFont_Coverage);

#ifndef NDEBUG
    bool LineHeightFinite = IsFiniteF32(Font->LineHeight);
    DASSERT(LineHeightFinite && Font->LineHeight > 0);

    for (uint32_t i = 0; i < Font->GlyphCount; ++i) {
        ui_font_glyph* Glyph = &Font->Glyphs[i];
        bool Finite = IsFiniteF32(Glyph->Advance) && IsFiniteF32(Glyph->Size.x) && IsFiniteF32(Glyph->Size.y) &&
                      IsFiniteF32(Glyph->Offset.x) && IsFiniteF32(Glyph->Offset.y);
        DASSERT(Finite);
        DASSERT(Glyph->Advance >= 0 && Glyph->Size.x >= 0 && Glyph->Size.y >= 0);
        DASSERT(Glyph->UV0.x >= 0 && Glyph->UV0.y >= 0 && Glyph->UV1.x <= 1 && Glyph->UV1.y <= 1);
        DASSERT(Glyph->UV1.x >= Glyph->UV0.x && Glyph->UV1.y >= Glyph->UV0.y);
    }
#endif

    Ui->Font = *Font;
}

struct ui_cluster
{
    uint32_t Codepoint;
    uint32_t Size;
    uint32_t Width;
};

static ui_cluster
UiTextCluster(const char* Text, uint32_t Size)
{
    uint8_t* Bytes = (uint8_t*)Text;
    if (Bytes[0] < 0x80 && (Size == 1 || Bytes[1] < 0x80))
        return ui_cluster{Bytes[0], 1, 1};

    ui_cluster Cluster{};
    Cluster.Size = Utf8Decode(Bytes, Size, &Cluster.Codepoint);
    Cluster.Width = CodepointWidth(Cluster.Codepoint);
    if (Cluster.Codepoint < 32)
        return Cluster;

    while (Cluster.Size < Size) {
        uint32_t Mark;
        uint32_t Length = Utf8Decode(Bytes + Cluster.Size, Size - Cluster.Size, &Mark);
        if (CodepointWidth(Mark))
            break;

        if (Cluster.Width && CodepointAttaches(Mark))
            Cluster.Codepoint = CodepointAttach(Cluster.Codepoint, Mark);

        Cluster.Size += Length;
    }

    return Cluster;
}

static uint32_t
UiClusterFloor(const char* Text, uint32_t Size, uint32_t At)
{
    uint32_t Begin = 0;
    while (Begin < At && Begin < Size) {
        uint32_t Next = Begin + UiTextCluster(Text + Begin, Size - Begin).Size;
        if (Next > At)
            break;

        Begin = Next;
    }

    return Begin;
}

static uint32_t
UiClusterCount(const char* Text, uint32_t Size)
{
    uint32_t Count = 0;
    for (uint32_t At = 0; At < Size; ++Count)
        At += UiTextCluster(Text + At, Size - At).Size;

    return Count;
}

static ui_font_glyph*
UiFontGlyph(ui_context* Ui, uint32_t Codepoint)
{
    uint32_t Index = Codepoint >= Ui->Font.FirstGlyph && Codepoint - Ui->Font.FirstGlyph < Ui->Font.GlyphCount
                         ? Codepoint - Ui->Font.FirstGlyph
                         : Ui->Font.FallbackGlyph;

    return &Ui->Font.Glyphs[Index];
}

static float
UiClusterAdvance(ui_context* Ui, ui_cluster* Cluster)
{
    if (Ui->Font.Load)
        return Ui->Font.CellAdvance * Cluster->Width;

    return Cluster->Width ? UiFontGlyph(Ui, Cluster->Codepoint)->Advance : 0;
}

static float
UiTextWidth(ui_context* Ui, const char* Text, uint32_t Count)
{
    float Width = 0;

    for (uint32_t At = 0; At < Count;) {
        ui_cluster Cluster = UiTextCluster(Text + At, Count - At);
        Width += UiClusterAdvance(Ui, &Cluster);
        At += Cluster.Size;
    }

    return Width;
}

static float2
UiCalcTextSize(ui_context* Ui, const char* Text, float Size)
{
    float Width = 0;
    float LineWidth = 0;
    float Height = Ui->Font.LineHeight;

    uint32_t Count = (uint32_t)strlen(Text);
    for (uint32_t At = 0; At < Count;) {
        ui_cluster Cluster = UiTextCluster(Text + At, Count - At);
        At += Cluster.Size;
        if (Cluster.Codepoint == '\n') {
            Width = MAX(Width, LineWidth);
            LineWidth = 0;
            Height += Ui->Font.LineHeight;
        } else {
            LineWidth += UiClusterAdvance(Ui, &Cluster);
        }
    }

    return float2{MAX(Width, LineWidth) * Size, Height * Size};
}

static float
UiGetTextLineHeight(ui_context* Ui)
{
    return Ui->Font.LineHeight;
}

static void
UiPushLayout(ui_context* Ui, ui_rect Content)
{
    DASSERT(Ui->LayoutDepth < UI_MAX_CLIP_DEPTH, "ui layout stack overflow");

    ui_layout_saved* Saved = &Ui->LayoutStack[Ui->LayoutDepth++];
    Saved->Layout = Ui->Layout;
    Saved->Cursor = Ui->Cursor;
    Saved->ItemMin = Ui->ItemMin;
    Saved->ItemMax = Ui->ItemMax;
    Saved->LastItemWidth = Ui->LastItemWidth;
    Saved->LastItemId = Ui->LastItemId;
    Saved->LastId = Ui->LastId;

    Ui->Layout.ContentMin = float2{Content.X, Content.Y};
    Ui->Layout.ContentMax = float2{Content.X + Content.W, Content.Y + Content.H};
    Ui->Layout.MaxPos = Ui->Layout.ContentMin;
    Ui->Layout.LineStartX = Content.X;
    Ui->Layout.LineTop = Content.Y;
    Ui->Layout.LineHeight = 0.0f;
    Ui->Layout.Indent = 0.0f;
    Ui->Layout.SameLinePending = false;
    Ui->Cursor = Ui->Layout.ContentMin;
}

static void
UiPopLayout(ui_context* Ui)
{
    DASSERT(Ui->LayoutDepth > 0, "ui layout stack underflow");

    ui_layout_saved* Saved = &Ui->LayoutStack[--Ui->LayoutDepth];
    Ui->Layout = Saved->Layout;
    Ui->Cursor = Saved->Cursor;
    Ui->ItemMin = Saved->ItemMin;
    Ui->ItemMax = Saved->ItemMax;
    Ui->LastItemWidth = Saved->LastItemWidth;
    Ui->LastItemId = Saved->LastItemId;
    Ui->LastId = Saved->LastId;
}

static void
UiItemSize(ui_context* Ui, float2 Size)
{
    if (!Ui->Layout.SameLinePending) {
        Ui->Layout.LineTop = Ui->Cursor.y;
        Ui->Layout.LineHeight = 0.0f;
    }

    Ui->Layout.SameLinePending = false;

    float2 Pos = Ui->Cursor;

    Ui->ItemMin = Pos;
    Ui->ItemMax = float2{Pos.x + Size.x, Pos.y + Size.y};
    Ui->Layout.LineHeight = MAX(Ui->Layout.LineHeight, Size.y);
    Ui->LastItemWidth = Size.x;

    Ui->Cursor.x = Ui->Layout.LineStartX;
    Ui->Cursor.y = Ui->Layout.LineTop + Ui->Layout.LineHeight + Ui->Style.ItemSpacing;

    Ui->Layout.MaxPos.x = MAX(Ui->Layout.MaxPos.x, Ui->ItemMax.x);
    Ui->Layout.MaxPos.y = MAX(Ui->Layout.MaxPos.y, Ui->ItemMax.y);

    if (Ui->GroupDepth > 0) {
        Ui->GroupMin.x = MIN(Ui->GroupMin.x, Ui->ItemMin.x);
        Ui->GroupMin.y = MIN(Ui->GroupMin.y, Ui->ItemMin.y);
        Ui->GroupMax.x = MAX(Ui->GroupMax.x, Ui->ItemMax.x);
        Ui->GroupMax.y = MAX(Ui->GroupMax.y, Ui->ItemMax.y);
    }
}

static void
UiBeginGroup(ui_context* Ui)
{
    DASSERT(Ui->GroupDepth < UI_MAX_CLIP_DEPTH, "ui group stack overflow");

    ui_group_saved* Saved = &Ui->GroupStack[Ui->GroupDepth++];
    Saved->Saved.Layout = Ui->Layout;
    Saved->Saved.Cursor = Ui->Cursor;
    Saved->Saved.ItemMin = Ui->ItemMin;
    Saved->Saved.ItemMax = Ui->ItemMax;
    Saved->Saved.LastItemWidth = Ui->LastItemWidth;
    Saved->Saved.LastItemId = Ui->LastItemId;
    Saved->Saved.LastId = Ui->LastId;
    Saved->GroupMin = Ui->GroupMin;
    Saved->GroupMax = Ui->GroupMax;

    Ui->GroupMin = float2{1.0e18f, 1.0e18f};
    Ui->GroupMax = float2{-1.0e18f, -1.0e18f};
}

static void
UiEndGroup(ui_context* Ui)
{
    DASSERT(Ui->GroupDepth > 0, "ui group stack underflow");

    float2 Min = Ui->GroupMin;
    float2 Max = Ui->GroupMax;

    ui_group_saved* Saved = &Ui->GroupStack[--Ui->GroupDepth];
    Ui->Layout = Saved->Saved.Layout;
    Ui->Cursor = Saved->Saved.Cursor;
    Ui->ItemMin = Saved->Saved.ItemMin;
    Ui->ItemMax = Saved->Saved.ItemMax;
    Ui->LastItemWidth = Saved->Saved.LastItemWidth;
    Ui->LastItemId = Saved->Saved.LastItemId;
    Ui->LastId = Saved->Saved.LastId;

    if (Max.x >= Min.x && Max.y >= Min.y) {
        UiItemSize(Ui, float2{Max.x - Min.x, Max.y - Min.y});
        Ui->ItemMin = Min;
        Ui->ItemMax = Max;
        Ui->LastItemWidth = Max.x - Min.x;
        Ui->Layout.MaxPos.x = MAX(Ui->Layout.MaxPos.x, Max.x);
        Ui->Layout.MaxPos.y = MAX(Ui->Layout.MaxPos.y, Max.y);
    }

    Ui->GroupMin = Saved->GroupMin;
    Ui->GroupMax = Saved->GroupMax;

    if (Ui->GroupDepth > 0) {
        Ui->GroupMin.x = MIN(Ui->GroupMin.x, Min.x);
        Ui->GroupMin.y = MIN(Ui->GroupMin.y, Min.y);
        Ui->GroupMax.x = MAX(Ui->GroupMax.x, Max.x);
        Ui->GroupMax.y = MAX(Ui->GroupMax.y, Max.y);
    }
}

static ui_rect
UiItemRect(ui_context* Ui)
{
    return UiRectMinMax(Ui->ItemMin, Ui->ItemMax);
}

static void
UiSameLine(ui_context* Ui, float OffsetFromStartX, float Spacing)
{
    if (OffsetFromStartX != 0.0f)
        Ui->Cursor.x = Ui->Layout.LineStartX + OffsetFromStartX;
    else
        Ui->Cursor.x = Ui->ItemMax.x + (Spacing >= 0.0f ? Spacing : Ui->Style.ItemSpacing);

    Ui->Cursor.y = Ui->Layout.LineTop;
    Ui->Layout.SameLinePending = true;
}

static void
UiNewLine(ui_context* Ui)
{
    Ui->Cursor.x = Ui->Layout.LineStartX;
    Ui->Cursor.y = Ui->Layout.LineTop + Ui->Layout.LineHeight + Ui->Style.ItemSpacing;
    Ui->Layout.LineTop = Ui->Cursor.y;
    Ui->Layout.LineHeight = 0.0f;
    Ui->Layout.SameLinePending = false;
}

static void
UiSpacing(ui_context* Ui)
{
    UiNewLine(Ui);
    Ui->Cursor.y += Ui->Style.ItemSpacing;
    Ui->Layout.LineTop = Ui->Cursor.y;
}

static void
UiDummy(ui_context* Ui, float2 Size)
{
    UiItemSize(Ui, Size);
}

static float
UiGetFrameHeight(ui_context* Ui)
{
    return Ui->Style.FrameHeight;
}

static float
UiGetFrameHeightWithSpacing(ui_context* Ui)
{
    return Ui->Style.FrameHeight + Ui->Style.ItemSpacing;
}

static float
UiGetTextLineHeightWithSpacing(ui_context* Ui)
{
    return UiGetTextLineHeight(Ui) + Ui->Style.ItemSpacing;
}

static float2
UiGetItemRectSize(ui_context* Ui)
{
    return float2{Ui->ItemMax.x - Ui->ItemMin.x, Ui->ItemMax.y - Ui->ItemMin.y};
}

static void
UiAlignTextToFramePadding(ui_context* Ui)
{
    Ui->AlignTextBaseline = true;
}

static float
UiTextBaselineOffset(ui_context* Ui)
{
    if (!Ui->AlignTextBaseline)
        return 0.0f;

    Ui->AlignTextBaseline = false;

    return MAX(0.0f, (Ui->Style.FrameHeight - UiGetTextLineHeight(Ui)) * 0.5f);
}

static void
UiSetNextItemOpen(ui_context* Ui, bool Open)
{
    Ui->NextItemOpenSet = true;
    Ui->NextItemOpen = Open;
}

static void
UiPushTextWrapPos(ui_context* Ui, float Position)
{
    if (Position <= 0.0f)
        Position = Ui->Layout.ContentMax.x + Position;

    DASSERT(Ui->WrapDepth < UI_MAX_CLIP_DEPTH, "ui wrap stack overflow");

    Ui->WrapStack[Ui->WrapDepth++] = Ui->WrapPos;
    Ui->WrapPos = Position;
}

static void
UiPopTextWrapPos(ui_context* Ui)
{
    DASSERT(Ui->WrapDepth > 0, "ui wrap stack underflow");

    Ui->WrapPos = Ui->WrapStack[--Ui->WrapDepth];
}

static void
UiPushItemWidth(ui_context* Ui, float Width)
{
    DASSERT(Ui->ItemWidthDepth < (int32_t)COUNT(Ui->ItemWidthStack), "ui item width stack overflow");

    Ui->ItemWidthStack[Ui->ItemWidthDepth++] = Ui->NextItemWidth;
    Ui->NextItemWidth = Width;
}

static void
UiPopItemWidth(ui_context* Ui)
{
    DASSERT(Ui->ItemWidthDepth > 0, "ui item width stack underflow");

    Ui->NextItemWidth = Ui->ItemWidthStack[--Ui->ItemWidthDepth];
}

static void
UiBeginDisabled(ui_context* Ui)
{
    Ui->DisabledDepth++;
}

static void
UiEndDisabled(ui_context* Ui)
{
    if (Ui->DisabledDepth > 0)
        Ui->DisabledDepth--;
}

static void
UiIndent(ui_context* Ui, float Amount)
{
    Ui->Layout.Indent += Amount;
    Ui->Layout.LineStartX += Amount;

    if (!Ui->Layout.SameLinePending)
        Ui->Cursor.x = Ui->Layout.LineStartX;
}

static void
UiUnindent(ui_context* Ui, float Amount)
{
    Ui->Layout.Indent = MAX(0.0f, Ui->Layout.Indent - Amount);
    Ui->Layout.LineStartX = MAX(Ui->Layout.ContentMin.x, Ui->Layout.LineStartX - Amount);

    if (!Ui->Layout.SameLinePending)
        Ui->Cursor.x = Ui->Layout.LineStartX;
}

static void
UiSetNextItemWidth(ui_context* Ui, float Width)
{
    Ui->NextItemWidth = Width;
}

static float
UiCalcItemWidth(ui_context* Ui)
{
    float Width = Ui->NextItemWidth;
    Ui->NextItemWidth = 0.0f;

    if (Width > 0.0f)
        return Width;

    float Available = Ui->Layout.ContentMax.x - Ui->Cursor.x;

    if (Width < 0.0f)
        return MAX(1.0f, Available + Width);

    if (Available <= 0.0f)
        Available = UI_DEFAULT_ITEM_WIDTH;

    return Available;
}

static float2
UiGetCursorPos(ui_context* Ui)
{
    return Ui->Cursor;
}

static void
UiSetCursorPos(ui_context* Ui, float2 Pos)
{
    Ui->Cursor = Pos;
    Ui->Layout.LineStartX = Pos.x;
    Ui->Layout.LineTop = Pos.y;
    Ui->Layout.LineHeight = 0.0f;
    Ui->Layout.SameLinePending = false;
}

static float2
UiGetContentRegionAvail(ui_context* Ui)
{
    return float2{Ui->Layout.ContentMax.x - Ui->Cursor.x, Ui->Layout.ContentMax.y - Ui->Cursor.y};
}

static float2
UiGetItemRectMin(ui_context* Ui)
{
    return Ui->ItemMin;
}

static float2
UiGetItemRectMax(ui_context* Ui)
{
    return Ui->ItemMax;
}

static bool
UiMouseInRect(ui_context* Ui, ui_rect R)
{
    return Ui->Mouse.x >= R.X && Ui->Mouse.x < R.X + R.W && Ui->Mouse.y >= R.Y && Ui->Mouse.y < R.Y + R.H;
}

enum ui_quad_mode
{
    UiQuad_Solid = 0,
    UiQuad_Text = 1,
    UiQuad_Image = 2,
    UiQuad_Fill = 3,
    UiQuad_TextCoverage = 4,
    UiQuad_Segment = 5,
    UiQuad_TextLcd = 6,
    UiQuad_TextLcdGray = 7,
};

static uint32_t
UiVertexColor(ui_context* Ui, uint32_t Color)
{
    if (Ui->DisabledDepth == 0)
        return Color;

    return (Color & 0x00FFFFFFu) | ((((Color >> 24) * 115u + 127u) / 255u) << 24);
}

static void
UiPushQuad(ui_context* Ui, float2 Min, float2 Max, float2 UVMin, float2 UVMax, uint32_t Color0, uint32_t Color1,
           uint32_t Color2, uint32_t Color3, float2 SdfMin, float2 SdfMax, float Radius, float Border, float Mode,
           float Texture)
{
    DASSERT(Ui->VertexCount + 4 <= Ui->MaxVertices, "ui vertex buffer overflow");
    DASSERT(Ui->IndexCount + 6 <= Ui->MaxIndices, "ui index buffer overflow");

    float4 Rect{(SdfMin.x + SdfMax.x) * 0.5f, (SdfMin.y + SdfMax.y) * 0.5f, (SdfMax.x - SdfMin.x) * 0.5f,
                (SdfMax.y - SdfMin.y) * 0.5f};
    if (Mode == (float)UiQuad_Segment)
        Rect = float4{SdfMin.x, SdfMin.y, SdfMax.x, SdfMax.y};

    float4 Shape{Radius, Border, Mode, Texture};
    uint32_t Base = Ui->VertexCount;

    uint32_t C0 = UiVertexColor(Ui, Color0);
    uint32_t C1 = UiVertexColor(Ui, Color1);
    uint32_t C2 = UiVertexColor(Ui, Color2);
    uint32_t C3 = UiVertexColor(Ui, Color3);

    Ui->Vertices[Base + 0] = ui_vertex{float2{Min.x, Min.y}, float2{UVMin.x, UVMin.y}, C0, Rect, Shape};
    Ui->Vertices[Base + 1] = ui_vertex{float2{Max.x, Min.y}, float2{UVMax.x, UVMin.y}, C1, Rect, Shape};
    Ui->Vertices[Base + 2] = ui_vertex{float2{Max.x, Max.y}, float2{UVMax.x, UVMax.y}, C2, Rect, Shape};
    Ui->Vertices[Base + 3] = ui_vertex{float2{Min.x, Max.y}, float2{UVMin.x, UVMax.y}, C3, Rect, Shape};

    Ui->VertexCount += 4;

    Ui->Indices[Ui->IndexCount++] = Base + 0;
    Ui->Indices[Ui->IndexCount++] = Base + 1;
    Ui->Indices[Ui->IndexCount++] = Base + 2;
    Ui->Indices[Ui->IndexCount++] = Base + 0;
    Ui->Indices[Ui->IndexCount++] = Base + 2;
    Ui->Indices[Ui->IndexCount++] = Base + 3;
}

static float
UiSnap(float Value, float Scale, float Origin)
{
    return (Round32(Value * Scale + Origin) - Origin) / Scale;
}

static void
UiSnapSpan(float* Min, float* Max, float Scale, float Origin)
{
    float Low = UiSnap(*Min, Scale, Origin);
    float High = UiSnap(*Max, Scale, Origin);
    if (High <= Low)
        High = Low + 1.0f / Scale;

    *Min = Low;
    *Max = High;
}

static void
UiEmitQuad(ui_context* Ui, float2 Min, float2 Max, float2 UVMin, float2 UVMax, uint32_t Color0, uint32_t Color1,
           uint32_t Color2, uint32_t Color3, float Radius, float Border, float Mode, float Texture)
{
    if (Max.x <= Min.x || Max.y <= Min.y)
        return;

    if ((Mode == (float)UiQuad_Solid || Mode == (float)UiQuad_Fill) && Radius == 0.0f && Border == 0.0f) {
        UiSnapSpan(&Min.x, &Max.x, Ui->Scale, Ui->Origin.x);
        UiSnapSpan(&Min.y, &Max.y, Ui->Scale, Ui->Origin.y);
        Mode = (float)UiQuad_Fill;
    }

    float X0 = MAX(Min.x, Ui->Clip.X);
    float Y0 = MAX(Min.y, Ui->Clip.Y);
    float X1 = MIN(Max.x, Ui->Clip.X + Ui->Clip.W);
    float Y1 = MIN(Max.y, Ui->Clip.Y + Ui->Clip.H);
    if (X1 <= X0 || Y1 <= Y0)
        return;

    float2 UV0{UVMin.x + (UVMax.x - UVMin.x) * ((X0 - Min.x) / (Max.x - Min.x)),
               UVMin.y + (UVMax.y - UVMin.y) * ((Y0 - Min.y) / (Max.y - Min.y))};

    float2 UV1{UVMin.x + (UVMax.x - UVMin.x) * ((X1 - Min.x) / (Max.x - Min.x)),
               UVMin.y + (UVMax.y - UVMin.y) * ((Y1 - Min.y) / (Max.y - Min.y))};

    UiPushQuad(Ui, float2{X0, Y0}, float2{X1, Y1}, UV0, UV1, Color0, Color1, Color2, Color3, Min, Max, Radius, Border,
               Mode, Texture);
}

static void
UiEmitRect(ui_context* Ui, ui_rect R, float2 UVMin, float2 UVMax, uint32_t Color)
{
    UiEmitQuad(Ui, float2{R.X, R.Y}, float2{R.X + R.W, R.Y + R.H}, UVMin, UVMax, Color, Color, Color, Color, 0.0f, 0.0f,
               UiQuad_Solid, (float)Ui->AtlasIndex);
}

static void
UiRectRounded(ui_context* Ui, ui_rect R, uint32_t Color, float Radius)
{
    float2 White{Ui->WhiteU, Ui->WhiteV};

    UiEmitQuad(Ui, float2{R.X, R.Y}, float2{R.X + R.W, R.Y + R.H}, White, White, Color, Color, Color, Color, Radius,
               0.0f, UiQuad_Solid, (float)Ui->AtlasIndex);
}

static void
UiRectStroked(ui_context* Ui, ui_rect R, uint32_t Color, float Radius, float Border)
{
    float2 White{Ui->WhiteU, Ui->WhiteV};

    UiEmitQuad(Ui, float2{R.X, R.Y}, float2{R.X + R.W, R.Y + R.H}, White, White, Color, Color, Color, Color, Radius,
               Border, UiQuad_Solid, (float)Ui->AtlasIndex);
}

static void
UiRectGradient(ui_context* Ui, ui_rect R, uint32_t TopLeft, uint32_t TopRight, uint32_t BottomRight,
               uint32_t BottomLeft)
{
    float2 White{Ui->WhiteU, Ui->WhiteV};

    UiEmitQuad(Ui, float2{R.X, R.Y}, float2{R.X + R.W, R.Y + R.H}, White, White, TopLeft, TopRight, BottomRight,
               BottomLeft, 0.0f, 0.0f, UiQuad_Solid, (float)Ui->AtlasIndex);
}

static void
UiCircle(ui_context* Ui, float2 Center, float Radius, uint32_t Color)
{
    UiRectRounded(Ui, ui_rect{Center.x - Radius, Center.y - Radius, Radius * 2.0f, Radius * 2.0f}, Color, Radius);
}

static void
UiSegment(ui_context* Ui, float2 A, float2 B, float Width, uint32_t Color)
{
    float Reach = Width * 0.5f + 1.0f / Ui->Scale;
    float X0 = MAX(MIN(A.x, B.x) - Reach, Ui->Clip.X);
    float Y0 = MAX(MIN(A.y, B.y) - Reach, Ui->Clip.Y);
    float X1 = MIN(MAX(A.x, B.x) + Reach, Ui->Clip.X + Ui->Clip.W);
    float Y1 = MIN(MAX(A.y, B.y) + Reach, Ui->Clip.Y + Ui->Clip.H);
    if (X1 <= X0 || Y1 <= Y0)
        return;

    float2 White{Ui->WhiteU, Ui->WhiteV};
    UiPushQuad(Ui, float2{X0, Y0}, float2{X1, Y1}, White, White, Color, Color, Color, Color, A, B,
               Width * 0.5f, 0.0f, UiQuad_Segment, (float)Ui->AtlasIndex);
}

#define UI_NO_QUAD 0xFFFFFFFFu

static uint32_t
UiReserveQuad(ui_context* Ui, uint32_t Color, float Radius, float Border)
{
    uint32_t Base = Ui->VertexCount;

    UiPushQuad(Ui, float2{}, float2{}, float2{}, float2{}, Color, Color, Color, Color, float2{}, float2{}, Radius,
               Border, UiQuad_Solid, (float)Ui->AtlasIndex);

    return Base;
}

static void
UiPatchQuad(ui_context* Ui, uint32_t Base, ui_rect R, float Radius, float Border)
{
    if (Base == UI_NO_QUAD)
        return;

    if (Base + 3 >= Ui->VertexCount)
        return;

    float4 Rect{R.X + R.W * 0.5f, R.Y + R.H * 0.5f, R.W * 0.5f, R.H * 0.5f};
    float2 Points[4] = {{R.X, R.Y}, {R.X + R.W, R.Y}, {R.X + R.W, R.Y + R.H}, {R.X, R.Y + R.H}};

    for (uint32_t i = 0; i < 4; ++i) {
        Ui->Vertices[Base + i].Position = Points[i];
        Ui->Vertices[Base + i].UV = float2{Ui->WhiteU, Ui->WhiteV};
        Ui->Vertices[Base + i].Rect = Rect;
        Ui->Vertices[Base + i].Shape.x = Radius;
        Ui->Vertices[Base + i].Shape.y = Border;
        Ui->Vertices[Base + i].Shape.z = (float)UiQuad_Solid;
        Ui->Vertices[Base + i].Shape.w = (float)Ui->AtlasIndex;
    }
}

static void
UiPushClipRect(ui_context* Ui, ui_rect R)
{
    DASSERT(Ui->ClipDepth < UI_MAX_CLIP_DEPTH, "ui clip stack overflow");

    Ui->ClipStack[Ui->ClipDepth++] = Ui->Clip;

    float X0 = MAX(Ui->Clip.X, R.X);
    float Y0 = MAX(Ui->Clip.Y, R.Y);
    float X1 = MIN(Ui->Clip.X + Ui->Clip.W, R.X + R.W);
    float Y1 = MIN(Ui->Clip.Y + Ui->Clip.H, R.Y + R.H);

    Ui->Clip = ui_rect{X0, Y0, MAX(0.0f, X1 - X0), MAX(0.0f, Y1 - Y0)};
}

static void
UiPopClipRect(ui_context* Ui)
{
    DASSERT(Ui->ClipDepth > 0, "ui clip stack underflow");

    Ui->Clip = Ui->ClipStack[--Ui->ClipDepth];
}

static ui_rect
UiScreenRect(ui_context* Ui)
{
    float X0 = -Ui->Origin.x / Ui->Scale;
    float Y0 = -Ui->Origin.y / Ui->Scale;
    float X1 = ((float)Ui->PhysicalWidth - Ui->Origin.x) / Ui->Scale;
    float Y1 = ((float)Ui->PhysicalHeight - Ui->Origin.y) / Ui->Scale;

    return ui_rect{X0, Y0, X1 - X0, Y1 - Y0};
}

static void
UiRect(ui_context* Ui, ui_rect R, uint32_t Color)
{
    float2 White{Ui->WhiteU, Ui->WhiteV};

    UiEmitRect(Ui, R, White, White, Color);
}

static void
UiFrame(ui_context* Ui, ui_rect R, float Thickness, uint32_t Color)
{
    if (Thickness <= 0.0f)
        return;

    UiRect(Ui, ui_rect{R.X, R.Y, R.W, Thickness}, Color);
    UiRect(Ui, ui_rect{R.X, R.Y + R.H - Thickness, R.W, Thickness}, Color);
    UiRect(Ui, ui_rect{R.X, R.Y, Thickness, R.H}, Color);
    UiRect(Ui, ui_rect{R.X + R.W - Thickness, R.Y, Thickness, R.H}, Color);
}

static uint32_t
UiMix(uint32_t A, uint32_t B, float T)
{
    uint32_t Out = A & 0xFF000000u;

    for (uint32_t Shift = 0; Shift < 24; Shift += 8) {
        float X = (float)((A >> Shift) & 255);
        float Y = (float)((B >> Shift) & 255);
        Out |= (uint32_t)(X + (Y - X) * T + 0.5f) << Shift;
    }

    return Out;
}

static void
UiGlossColors(ui_context* Ui, uint32_t Color, bool Pressed, uint32_t* Top, uint32_t* Bottom)
{
    uint32_t Light = UiMix(Color, 0x00FFFFFFu, Ui->Style.Gloss);
    uint32_t Dark = UiMix(Color, 0, Ui->Style.Gloss * 0.25f);

    *Top = Pressed ? Dark : Light;
    *Bottom = Pressed ? Light : Dark;
}

static void
UiRectGloss(ui_context* Ui, ui_rect R, uint32_t Color, float Radius, bool Pressed)
{
    uint32_t Top = 0;
    uint32_t Bottom = 0;
    UiGlossColors(Ui, Color, Pressed, &Top, &Bottom);

    float2 White{Ui->WhiteU, Ui->WhiteV};
    UiEmitQuad(Ui, float2{R.X, R.Y}, float2{R.X + R.W, R.Y + R.H}, White, White, Top, Top, Bottom, Bottom, Radius,
               0.0f, UiQuad_Solid, (float)Ui->AtlasIndex);
}

static void
UiGlossButton(ui_context* Ui, ui_rect R, uint32_t Color, float Radius, bool Pressed)
{
    UiRectGloss(Ui, R, Color, Radius, Pressed);
    UiRectStroked(Ui, R, Ui->Style.Border, Radius, Ui->Style.FrameBorderSize);
}

static void
UiGlyphQuad(ui_context* Ui, float X, float Y, float Size, uint32_t Color, uint32_t Codepoint)
{
    ui_loaded_glyph Loaded{};
    if (Ui->Font.Load)
        Loaded = Ui->Font.Load(Ui->Font.LoadContext, Codepoint);
    else
        Loaded = ui_loaded_glyph{*UiFontGlyph(Ui, Codepoint), Ui->Font.Mode, Ui->AtlasIndex};

    ui_font_glyph* Glyph = &Loaded.Glyph;
    if (Glyph->Size.x <= 0 || Glyph->Size.y <= 0)
        return;

    ui_quad_mode Mode = UiQuad_Text;
    if (Loaded.Mode == UiFont_Coverage) {
        Mode = UiQuad_TextCoverage;
    } else if (Loaded.Mode == UiFont_Lcd) {
        Mode = Size == 1 ? UiQuad_TextLcd : UiQuad_TextLcdGray;
    } else if (Loaded.Mode == UiFont_Color) {
        Mode = UiQuad_Image;
        Color |= 0x00FFFFFFu;
    }

    float2 P0{X + Glyph->Offset.x * Size, Y + Glyph->Offset.y * Size};
    float2 P1 = P0 + Glyph->Size * Size;
    UiEmitQuad(Ui, P0, P1, Glyph->UV0, Glyph->UV1, Color, Color, Color, Color, 0.0f, 0.0f, Mode, (float)Loaded.TextureIndex);
}

static void
UiTextRange(ui_context* Ui, float X, float Y, float Size, uint32_t Color, const char* Text, uint32_t Count)
{
    bool Snap = Ui->Font.Load && Size == 1;
    float CursorX = X;

    for (uint32_t At = 0; At < Count;) {
        ui_cluster Cluster = UiTextCluster(Text + At, Count - At);
        At += Cluster.Size;
        if (Cluster.Codepoint == '\n') {
            CursorX = X;
            Y += Ui->Font.LineHeight * Size;
            continue;
        }

        if (Cluster.Width && Cluster.Codepoint != ' ')
            UiGlyphQuad(Ui, Snap ? UiSnap(CursorX, Ui->Scale, Ui->Origin.x) : CursorX,
                        Snap ? UiSnap(Y, Ui->Scale, Ui->Origin.y) : Y, Size, Color, Cluster.Codepoint);

        CursorX += UiClusterAdvance(Ui, &Cluster) * Size;
    }
}

static void
UiText(ui_context* Ui, float X, float Y, float Size, uint32_t Color, const char* Text)
{
    UiTextRange(Ui, X, Y, Size, Color, Text, (uint32_t)strlen(Text));
}

static void
UiTextf(ui_context* Ui, float X, float Y, float Size, uint32_t Color, const char* Format, ...)
{
    char Buffer[512];
    va_list Args;

    va_start(Args, Format);
    vsnprintf(Buffer, sizeof(Buffer), Format, Args);
    va_end(Args);

    UiText(Ui, X, Y, Size, Color, Buffer);
}

static void
UiTextCentered(ui_context* Ui, ui_rect R, float Size, uint32_t Color, const char* Text)
{
    float2 Extent = UiCalcTextSize(Ui, Text, Size);

    UiText(Ui, R.X + (R.W - Extent.x) * 0.5f, R.Y + (R.H - Extent.y) * 0.5f, Size, Color, Text);
}

static void
UiTextLine(ui_context* Ui, float Size, uint32_t Color, const char* Format, ...)
{
    char Buffer[512];
    va_list Args;

    va_start(Args, Format);
    vsnprintf(Buffer, sizeof(Buffer), Format, Args);
    va_end(Args);

    float2 Extent = UiCalcTextSize(Ui, Buffer, Size);
    float Offset = UiTextBaselineOffset(Ui);

    UiText(Ui, Ui->Cursor.x, Ui->Cursor.y + Offset, Size, Color, Buffer);
    UiItemSize(Ui, Extent);
}

static void
UiTextDisabled(ui_context* Ui, const char* Text)
{
    float2 Extent = UiCalcTextSize(Ui, Text, 1.0f);
    float Offset = UiTextBaselineOffset(Ui);

    UiText(Ui, Ui->Cursor.x, Ui->Cursor.y + Offset, 1.0f, Ui->Style.TextDisabled, Text);
    UiItemSize(Ui, Extent);
}

static void
UiTextWrapped(ui_context* Ui, float WrapWidth, const char* Text)
{
    float LineHeight = Ui->Font.LineHeight + 2.0f;
    float LineX = Ui->Cursor.x;
    float LineY = Ui->Cursor.y;
    float Used = 0;
    float MaxUsed = 0;

    if (WrapWidth <= 0)
        WrapWidth = Ui->WrapPos > 0 ? Ui->WrapPos - LineX : Ui->Layout.ContentMax.x - LineX;

    WrapWidth = MAX(WrapWidth, 1.0f);

    const char* At = Text;

    while (*At) {
        if (*At == '\n') {
            MaxUsed = MAX(MaxUsed, Used);
            Used = 0;
            LineY += LineHeight;
            ++At;
            continue;
        }

        const char* End = At;

        while (*End && *End != ' ' && *End != '\n')
            ++End;

        if (End == At)
            ++End;

        float Width = UiTextWidth(Ui, At, (uint32_t)(End - At));
        if (Used > 0 && Used + Width > WrapWidth) {
            MaxUsed = MAX(MaxUsed, Used);
            Used = 0;
            LineY += LineHeight;
        }

        while (At < End) {
            ui_cluster Cluster = UiTextCluster(At, (uint32_t)(End - At));
            float Advance = UiClusterAdvance(Ui, &Cluster);
            if (Used > 0 && Used + Advance > WrapWidth) {
                MaxUsed = MAX(MaxUsed, Used);
                Used = 0;
                LineY += LineHeight;
            }

            if (*At != ' ' || Used > 0) {
                UiTextRange(Ui, LineX + Used, LineY, 1, Ui->Style.Text, At, Cluster.Size);
                Used += Advance;
            }

            At += Cluster.Size;
        }
    }

    MaxUsed = MAX(MaxUsed, Used);
    UiDummy(Ui, float2{MaxUsed, LineY - Ui->Cursor.y + LineHeight});
}

static void
UiLabelText(ui_context* Ui, const char* Label, const char* Text)
{
    float2 Extent = UiCalcTextSize(Ui, Text, 1.0f);

    UiText(Ui, Ui->Cursor.x, Ui->Cursor.y, 1.0f, Ui->Style.Text, Text);

    if (Label) {
        UiPushIdStr(Ui, Label);
        UiTextDisabled(Ui, Label);
        UiPopId(Ui);
    } else {
        UiItemSize(Ui, Extent);
    }
}

static void
UiBulletText(ui_context* Ui, const char* Text)
{
    float2 Extent = UiCalcTextSize(Ui, Text, 1.0f);
    float Height = UiGetTextLineHeight(Ui);

    UiText(Ui, Ui->Cursor.x, Ui->Cursor.y, 1.0f, Ui->Style.TextDisabled, "-");
    UiText(Ui, Ui->Cursor.x + 10.0f, Ui->Cursor.y, 1.0f, Ui->Style.Text, Text);
    UiItemSize(Ui, float2{Extent.x + 10.0f, Height});
}

static void
UiSeparator(ui_context* Ui)
{
    float Width = Ui->Layout.ContentMax.x - Ui->Layout.ContentMin.x;

    UiItemSize(Ui, float2{Width, 1.0f});

    ui_rect R = UiItemRect(Ui);
    UiRect(Ui, R, Ui->Style.Separator);
}

static void
UiSeparatorText(ui_context* Ui, const char* Label)
{
    float Width = Ui->Layout.ContentMax.x - Ui->Layout.ContentMin.x;
    float Height = UiGetTextLineHeight(Ui);
    float2 Text = UiCalcTextSize(Ui, Label, 1.0f);

    UiItemSize(Ui, float2{Width, Height});

    ui_rect R = UiItemRect(Ui);
    float TextW = Text.x + 12.0f;

    UiText(Ui, R.X, R.Y, 1.0f, Ui->Style.TextDisabled, Label);
    UiRect(Ui, ui_rect{R.X + TextW, R.Y + Height * 0.5f, MAX(0.0f, Width - TextW), 1.0f}, Ui->Style.Separator);
}

static void
UiAddChunk(ui_context* Ui, uint32_t Begin, uint32_t End, int32_t Layer, int32_t Order)
{
    if (Ui->ChunksCount >= UI_MAX_CHUNK)
        return;

    if (End <= Begin)
        return;

    ui_chunk* Chunk = &Ui->Chunks[Ui->ChunksCount++];
    Chunk->Begin = Begin;
    Chunk->End = End;
    Chunk->Layer = Layer;
    Chunk->Order = Order;
}

static void
UiPushChunk(ui_context* Ui)
{
    DASSERT(Ui->ChunkDepth < UI_MAX_CHUNK, "ui chunk stack overflow");

    Ui->ChunkStack[Ui->ChunkDepth++] = Ui->IndexCount;
}

static void
UiPopChunk(ui_context* Ui, int32_t Layer, int32_t Order)
{
    DASSERT(Ui->ChunkDepth > 0, "ui chunk stack underflow");

    uint32_t Begin = Ui->ChunkStack[--Ui->ChunkDepth];

    UiAddChunk(Ui, Begin, Ui->IndexCount, Layer, Order);
}

static bool
UiChunkLess(ui_chunk* A, ui_chunk* B)
{
    if (A->Layer != B->Layer)
        return A->Layer < B->Layer;

    return A->Order < B->Order;
}

static bool
UiChunkContains(ui_chunk* A, ui_chunk* B)
{
    return A != B && A->Begin <= B->Begin && B->End <= A->End && (A->End - A->Begin) > (B->End - B->Begin);
}

static void
UiEmitChunkTree(ui_context* Ui, int32_t (*Children)[UI_MAX_CHUNK], const int32_t* ChildCount, ui_chunk* Chunks,
                int32_t Index, uint32_t Begin, uint32_t End, uint32_t* Out)
{
    uint32_t Pos = Begin;

    for (int32_t c = 0; c < ChildCount[Index]; ++c) {
        int32_t Child = Children[Index][c];
        uint32_t ChildBegin = Chunks[Child].Begin;
        uint32_t ChildEnd = Chunks[Child].End;

        if (ChildBegin < Pos)
            continue;

        uint32_t N = ChildBegin - Pos;

        memcpy(&Ui->Indices[*Out], &Ui->IndexScratch[Pos], (size_t)N * sizeof(uint32_t));
        *Out += N;

        UiEmitChunkTree(Ui, Children, ChildCount, Chunks, Child, ChildBegin, ChildEnd, Out);
        Pos = ChildEnd;
    }

    uint32_t N = End - Pos;

    memcpy(&Ui->Indices[*Out], &Ui->IndexScratch[Pos], (size_t)N * sizeof(uint32_t));
    *Out += N;
}

static void
UiPromoteChunks(ui_context* Ui)
{
    if (Ui->ChunksCount == 0)
        return;

    if (Ui->IndexCount == 0)
        return;

    uint32_t Count = Ui->ChunksCount;
    ui_chunk* Chunks = Ui->Chunks;
    int32_t Parent[UI_MAX_CHUNK];

    for (uint32_t i = 0; i < Count; ++i) {
        Parent[i] = -1;

        for (uint32_t j = 0; j < Count; ++j) {
            if (!UiChunkContains(&Chunks[j], &Chunks[i]))
                continue;

            if (Parent[i] < 0 || (Chunks[Parent[i]].End - Chunks[Parent[i]].Begin) > (Chunks[j].End - Chunks[j].Begin))
                Parent[i] = (int32_t)j;
        }
    }

    int32_t Children[UI_MAX_CHUNK + 1][UI_MAX_CHUNK];
    int32_t ChildCount[UI_MAX_CHUNK + 1];

    memset(ChildCount, 0, sizeof(ChildCount));

    for (uint32_t i = 0; i < Count; ++i) {
        int32_t P = Parent[i] < 0 ? (int32_t)Count : Parent[i];

        Children[P][ChildCount[P]++] = (int32_t)i;
    }

    for (uint32_t p = 0; p <= Count; ++p) {
        for (int32_t i = 1; i < ChildCount[p]; ++i) {
            int32_t Key = Children[p][i];
            int32_t j = i;

            while (j > 0 && UiChunkLess(&Chunks[Key], &Chunks[Children[p][j - 1]])) {
                Children[p][j] = Children[p][j - 1];
                j--;
            }

            Children[p][j] = Key;
        }
    }

    memcpy(Ui->IndexScratch, Ui->Indices, (size_t)Ui->IndexCount * sizeof(uint32_t));

    uint32_t Out = 0;

    UiEmitChunkTree(Ui, Children, ChildCount, Chunks, (int32_t)Count, 0, Ui->IndexCount, &Out);

    DASSERT(Out == Ui->IndexCount, "ui chunk promotion lost indices");
}
