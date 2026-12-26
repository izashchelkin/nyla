#define INPUT_QUEUE_CAPACITY (1u << 20)
#define INPUT_SEGMENT_CAPACITY 256u
#define PROFILE_CAPACITY 64u
#define PROFILE_NAME_CAPACITY 49u
#define PROFILE_ENDPOINT_CAPACITY 256u
#define PICKER_ERROR_CAPACITY 128u
#define STATUS_CAPACITY (36u << 10)
#define TITLE_CAPACITY 256u

#define CONNECTION_PENDING (1u << 0)
#define CONNECTION_SUBSCRIBED (1u << 1)
#define CONNECTION_SNAPSHOT_READY (1u << 2)
#define CONNECTION_PALETTE_WANTED (1u << 3)

struct connection
{
    alloc*               Scratch;
    connection_transport Transport;
    response             Response;
    response             Incoming;
    term_command_buffer  Outgoing;
    uint64_t             KeepaliveAt;
    uint32_t             Flags;
    uint32_t             Received;
    uint32_t             PayloadCapacity;
    uint32_t             PayloadReceived;
    uint16_t             Sent;

    snapshot_header* Snapshot;
    request*         Request;
    uint8_t*         Payload;
    shared_memchunk  Shared[MAX_SNAPSHOTS];
};

struct backend_profile
{
    uint32_t LastSessionId;

    char Name[PROFILE_NAME_CAPACITY];
    char Endpoint[PROFILE_ENDPOINT_CAPACITY];
};

struct profile_store
{
    char Directory[256];
    char EndpointDirectory[256];
};

enum backend_connect_result
{
    BackendConnected,
    BackendConnectPending,
    BackendConnectFailed,
};

struct startup_result
{
    alloc            Scratch;
    connection       Connection;
    backend_profile* Profile;
    profile_store*   Store;
    bool             CommandMode;
};

#if defined(FRONTEND)

enum instance_kind : uint32_t
{
    Instance_Background,
    Instance_Glyph,
    Instance_Underline,
    Instance_Strike,
    Instance_CursorBlock,
    Instance_CursorUnderline,
    Instance_CursorBar,
    Instance_Block,
    Instance_Box,
    Instance_Rule,
};

struct instance
{
    uint32_t Cell;
    uint32_t Glyph;
    uint32_t Color;
};

#define VIEW_TITLE_DIRTY (1u << 0)
#define VIEW_IN_ALT_SCREEN (1u << 1)
#define VIEW_APPLICATION_CURSOR_KEYS (1u << 2)
#define VIEW_BRACKETED_PASTE (1u << 3)
#define VIEW_FOCUS_REPORTING (1u << 4)
#define VIEW_CURSOR_VISIBLE (1u << 5)
#define VIEW_SELECTING (1u << 6)
#define VIEW_SELECTED (1u << 7)
#define VIEW_SCROLLBAR_PRESSED (1u << 8)
#define VIEW_SCROLLBAR_DRAGGING (1u << 9)
#define VIEW_WIN32_INPUT (1u << 10)

struct cell_point
{
    uint64_t Row;
    uint32_t Col;
};

struct viewport
{
    alloc        CellAlloc;
    uint64_t     Generation;
    uint64_t     Revision;
    uint64_t     HistorySequence;
    uint64_t     HistoryEpoch;
    cell_point   SelectionStart;
    cell_point   SelectionEnd;
    cell_point   SelectionAnchor;
    cell_point   SelectionAnchorEnd;
    uint32_t     Flags;
    uint32_t     HistoryRows;
    uint32_t     Scroll;
    uint32_t     PublishedScroll;
    float        ScrollSubcell;
    bool         ExtraRow;
    int32_t      ScrollbarGrab;
    uint16_t     Cols;
    uint16_t     Rows;
    uint16_t     CellCols;
    uint16_t     CellRows;
    uint16_t     CursorCol;
    uint16_t     CursorRow;
    uint16_t     TitleSize;
    cursor_style CursorStyle;
    mouse_mode   MouseMode;
    mouse_format MouseFormat;

    decoded_cell* Cells;
    uint8_t*      Title;
    uint8_t*      Wrapped;
};

struct input_segment
{
    uint32_t SessionId;
    uint16_t Cols;
    uint16_t Rows;
    uint32_t Size;
};

#define INPUT_MOUSE_LEFT (1u << 0)
#define INPUT_MOUSE_MIDDLE (1u << 1)
#define INPUT_MOUSE_RIGHT (1u << 2)
#define INPUT_MOUSE_MASK (INPUT_MOUSE_LEFT | INPUT_MOUSE_MIDDLE | INPUT_MOUSE_RIGHT)
#define INPUT_FEEDBACK_PENDING (1u << 3)
#define INPUT_SELECTION_SCROLLED (1u << 4)
#define SELECTION_SCROLL_US 50000

struct input
{
    uint64_t   ClickAt;
    cell_point ClickPoint;
    uint64_t   SelectionScrollAt;
    int32_t    SelectionX;
    int32_t    SelectionY;
    uint32_t   SelectionClicks;
    uint32_t   Begin;
    uint32_t   End;
    uint32_t   Epoch;
    uint32_t   RequestEpoch;
    uint32_t   SegmentBegin;
    uint32_t   SegmentEnd;
    bool       Keys[KEY_COUNT];
    uint32_t   Flags;
    uint64_t   RetryAt;

    input_segment* Segments;
    uint8_t*       Pending;
};

#define CLIPBOARD_WANTED (1u << 0)
#define CLIPBOARD_PID_WANTED (1u << 1)
#define CLIPBOARD_PASTE_PENDING (1u << 2)
#define CLIPBOARD_PASTE_CONFIRM (1u << 3)
#define CLIPBOARD_PRIMARY_WANTED (1u << 4)
#define CLIPBOARD_PRIMARY_REQUESTED (1u << 5)

struct frontend_clipboard
{
    uint32_t   Size;
    copy_range Range;
    uint32_t   SessionId;
    uint32_t   PidSessionId;
    uint32_t   PasteSessionId;
    uint8_t    PasteBackend;
    uint32_t   PasteSize;
    uint32_t   PasteLines;
    uint32_t   PasteRows;
    uint32_t   PasteCols;
    uint32_t   PasteScroll;
    alloc      PasteAlloc;
    uint32_t*  PasteOffsets;
    uint32_t   Flags;

    uint8_t* Data;
    uint8_t* PasteBytes;
};

#define BACKEND_PICKER_OPEN (1u << 0)
#define BACKEND_PICKER_CREATING (1u << 1)

#define SETTINGS_PICKER_OPEN (1u << 0)
#define SETTINGS_PICKER_MISSING (1u << 1)
#define SETTINGS_PAGE_FONT 0
#define SETTINGS_PAGE_RENDERING 1
#define SETTINGS_PAGE_SCALE 2
#define SETTINGS_PAGE_THEME 3
#define SETTINGS_PAGE_COUNT 4

struct settings_picker
{
    uint32_t Flags;
    uint8_t  Page;
    uint8_t  Choice;
    uint16_t Themes;
};

struct backend_picker
{
    uint8_t        Count;
    uint8_t        Current;
    uint8_t        Choice;
    uint32_t       Flags;
    profile_store* Store;

    char*            Name;
    char*            Error;
    backend_profile* Items;
};

struct session_info
{
    uint32_t Id;
    uint32_t Pid;
    char     Name[SESSION_NAME_CAPACITY];
};

#define SESSION_READY (1u << 0)
#define SESSION_SYNCING (1u << 1)
#define SESSION_SIZE_MISMATCH (1u << 2)
#define SESSION_CREATE_WANTED (1u << 3)
#define SESSION_SELECT_PENDING (1u << 4)
#define SESSION_RESIZE_WANTED (1u << 5)
#define SESSION_INITIAL (1u << 6)
#define SESSION_SUBSCRIPTION_WANTED (1u << 7)

struct session_state
{
    uint32_t      Flags;
    uint32_t      SessionId;
    uint16_t      SessionCount;
    uint32_t      KillWanted;
    uint32_t      ObservedScroll;
    uint64_t      ConnectAt;
    uint64_t      ConnectUntil;
    uint64_t      SnapshotAck;
    session_info* Sessions;
};

#define SESSION_PICKER_OPEN (1u << 0)
#define SESSION_PICKER_KILL_PENDING (1u << 1)

struct session_picker
{
    uint32_t Flags;
    uint8_t  Choice;
    uint32_t KillTarget;
};

struct frontend_status
{
    uint16_t Size;
    uint16_t Prefix;
    uint16_t Start;
    uint16_t End;

    char* Text;
};

#define RENDERER_CONTENT_VALID (1u << 0)
#define RENDERER_OUTPUT_VALID (1u << 1)
#define RENDERER_DIRTY (1u << 2)
#define RENDERER_REDRAW (1u << 3)
#define RENDERER_LIVE_RESIZE (1u << 4)
#define RENDERER_RESIZE_PENDING (1u << 5)
#define RENDERER_CURSOR_DRAWN (1u << 6)
#define RENDERER_URGENT (1u << 7)
#define RENDERER_HIDDEN (1u << 8)
#define RENDER_SETTLE_US 4000
#define VSYNC_SAMPLE_US 250000
#define COPY_FEEDBACK_US 50000
#define UI_DIM_WEIGHT 128
#define UI_RULE_WEIGHT 48
#define PASTE_CONTROL_FG 1u
#define FONT_FAMILY_COUNT 9
#define FONT_AVAILABLE(Scale, Lcd) (1u << ((Scale) * 2 + (Lcd)))
#define FONT_AVAILABLE_GRAYSCALE 0x15u
#define FONT_AVAILABLE_LCD 0x2au
#define FONT_ZOOM_COUNT 5
#define FONT_ZOOM_NORMAL 2

struct frontend_redraw;

struct frontend_renderer
{
    text_font*            Fonts[FONT_ZOOM_COUNT];
    text_font*            Font;
    uint32_t              UiScale;
    uint32_t              LcdOrder;
    uint32_t              Rendering;
    uint32_t              Scaling;
    uint32_t              Family;
    uint32_t              Theme;
    uint8_t               FontAvailable[FONT_FAMILY_COUNT];
    rhi_cmdlist           Cmd;
    rhi_shader            CellVertex;
    rhi_shader            CellPixel;
    uint32_t              Palette[CELL_COLOR_COUNT];
    float3                ClearColor;
    float3                SheetColor;
    rhi_graphics_pipeline Pipeline;
    rhi_graphics_pipeline ScrollbarPipeline;
    rhi_buffer            Instances;
    uint32_t              InstanceCapacity;
    uint32_t              ContentFirst;
    uint32_t              ContentCount;
    uint32_t              ScrollbarFirst;
    uint16_t              ScrollbarCount;
    uint32_t              Flags;

    rhi_target       Output;
    uint32_t         Width;
    uint32_t         Height;
    uint64_t         CursorBlinkStart;
    uint64_t         CopyStart;
    uint64_t         NextFrame;
    uint64_t         FrameInterval;
    uint64_t         UrgentAt;
    uint64_t         PendingAt;
    uint64_t         WakeAt;
    frontend_redraw* Redraw;
};

#define SEARCH_OPEN (1u << 0)
#define SEARCH_EDITING (1u << 1)
#define SEARCH_READY (1u << 2)
#define SEARCH_BEGIN_WANTED (1u << 3)
#define SEARCH_END_WANTED (1u << 4)
#define SEARCH_WANTED (1u << 5)
#define SEARCH_FOUND (1u << 6)
#define SEARCH_FAILED (1u << 7)
#define SEARCH_WRAPPED (1u << 8)
#define SEARCH_BACKWARD (1u << 9)
#define SEARCH_OVERVIEW_WANTED (1u << 10)

struct frontend_search
{
    uint32_t Flags;
    uint32_t Revision;
    uint32_t RequestRevision;
    uint16_t Size;
    uint16_t Cursor;
    uint32_t Scanned;
    uint32_t Total;
    uint32_t OverviewRevision;
    uint32_t OverviewRequestRevision;
    uint32_t OverviewScanned;
    uint32_t OverviewTotal;
    uint32_t Matches;
    uint32_t MatchIndex;
    uint8_t  Recenter;
    int32_t  Padding;
    uint64_t Start;
    uint64_t Origin;
    uint64_t First;
    uint64_t Last;
    uint64_t PreviousEpoch;
    uint8_t  Bins[SEARCH_OVERVIEW_BINS / 8];

    uint64_t* Positions;
    uint8_t*  Text;
};

#define APP_COMMAND_MODE (1u << 0)
#define APP_QUIT (1u << 1)

struct frontend
{
    alloc              Scratch;
    viewport           Screen;
    input              Input;
    frontend_clipboard Clipboard;
    connection         Connection;
    session_state      SessionState;
    session_picker     SessionPicker;
    uint32_t           Flags;
    backend_picker     BackendPicker;
    settings_picker    SettingsPicker;
    frontend_status    Status;
    frontend_renderer  Renderer;
    frontend_search    Search;
};

struct scrollbar
{
    int32_t  Left;
    int32_t  Width;
    int32_t  TrackLeft;
    int32_t  TrackWidth;
    int32_t  Top;
    int32_t  Height;
    int32_t  ThumbTop;
    int32_t  ThumbHeight;
    uint16_t Begin;
    uint16_t End;
};

struct draw
{
    float2   OutputSize;
    float2   CellSize;
    uint32_t Atlas;
    uint32_t Sampler;
    uint32_t ColorAtlas;
    uint32_t Glyphs;
    float    Baseline;
    uint32_t Padding;
    float    ScrollOffset;
    float    ViewRows;
};

struct scrollbar_draw
{
    float2 OutputSize;
    float2 Origin;
    float2 Size;
    float  MarkerWidth;
    float  Scale;
};

struct redraw_frame
{
    rhi_render_target_view Color;
    draw                   Draw;
    scrollbar_draw         ScrollbarDraw;
    float3                 Clear;
    instance               Cursor;
    instance*              Bar;
    uint32_t               BarCount;
    uint32_t               First;
    uint32_t               ScrollbarFirst;
    uint32_t               Count;
    uint32_t               Width;
    uint32_t               Height;
    bool                   CursorDrawn;
    bool                   Invalid;
};

struct win32_key
{
    key      Key;
    uint16_t Vk;
    uint16_t Scan;
    uint16_t Char;
    uint16_t State;
};

#define WIN32_RIGHT_ALT 0x01u
#define WIN32_LEFT_ALT 0x02u
#define WIN32_RIGHT_CTRL 0x04u
#define WIN32_LEFT_CTRL 0x08u
#define WIN32_SHIFT 0x10u
#define WIN32_ENHANCED 0x100u

#endif

static_assert(PROFILE_CAPACITY <= UINT8_MAX && MAX_SESSIONS - 1 <= UINT8_MAX);
static_assert(MAX_SESSIONS <= UINT16_MAX && STATUS_CAPACITY <= UINT16_MAX);
static_assert(TITLE_CAPACITY <= UINT16_MAX && SEARCH_CAPACITY <= UINT16_MAX);
static_assert(MAX_COLS <= UINT16_MAX && MAX_ROWS * 8 <= UINT16_MAX);
static_assert(REQUEST_HEADER_SIZE + INPUT_CAPACITY <= UINT16_MAX);
static_assert(SEARCH_OVERVIEW_BINS * 2 + 4 <= UINT16_MAX);
