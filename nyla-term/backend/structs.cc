#define PTY_QUEUE_CAPACITY (1u << 20)
#define PTY_COMMAND_CAPACITY 4096u

#define REPLY_CAPACITY 4096u
#define OSC_CAPACITY 256u
#define SCROLLBACK_POOL_BYTES (48u << 20)

struct cell_style
{
    uint16_t Attrs;
    uint16_t Colors[3];
};

struct cells
{
    uint32_t*   Codepoints;
    cell_style* Styles;
    uint64_t    Size;
};

enum parser_state : uint8_t
{
    Parser_Ground,
    Parser_Esc,
    Parser_Csi,
    Parser_EscCharset,
    Parser_Osc,
    Parser_OscEsc,
    Parser_Dcs,
    Parser_DcsEsc,
};

#define MAX_CSI_PARAMS 16u

#define SCREEN_IN_ALT_SCREEN (1u << 0)
#define SCREEN_APPLICATION_CURSOR_KEYS (1u << 1)
#define SCREEN_BRACKETED_PASTE (1u << 2)
#define SCREEN_FOCUS_REPORTING (1u << 3)
#define SCREEN_AUTO_WRAP (1u << 4)
#define SCREEN_INSERT_MODE (1u << 5)
#define SCREEN_ORIGIN_MODE (1u << 6)
#define SCREEN_CURSOR_VISIBLE (1u << 7)
#define SCREEN_PARAM_HAS_DIGITS (1u << 8)
#define SCREEN_OSC_OVERFLOW (1u << 9)
#define SCREEN_SAVED_ORIGIN (1u << 10)
#define SCREEN_WIN32_INPUT (1u << 11)
#define SCREEN_SUBPARAM (1u << 16)

struct screen
{
    alloc    ScreenAlloc;
    cells    Cells;
    cells    Primary;
    cells    Alt;
    cells    Scrollback;
    byteview PrimaryWrapped;
    byteview AltWrapped;
    byteview ActiveWrapped;
    byteview ScrollbackWrapped;
    uint64_t HistorySequence;
    uint64_t HistoryEpoch;
    uint32_t Flags;

    uint16_t     Cols;
    uint16_t     Rows;
    uint16_t     CursorCol;
    uint16_t     CursorRow;
    uint16_t     ScrollTop;
    uint16_t     ScrollBot;
    uint32_t     CurBg;
    uint16_t     CurAttrs;
    uint32_t     CurFg;
    cursor_style CursorStyle;
    mouse_mode   MouseMode;
    mouse_format MouseFormat;

    uint16_t SavedCursorCol[2];
    uint16_t SavedCursorRow[2];
    uint32_t SavedBg[2];
    uint16_t SavedAttrs[2];
    uint32_t SavedFg[2];
    uint8_t  SavedCharsets[2][4];
    uint8_t  SavedActiveCharset[2];
    uint16_t ScrollbackHistory;
    uint16_t ScrollbackCap;
    uint16_t ScrollbackHead;
    uint16_t ScrollbackCount;

    uint32_t     Params[MAX_CSI_PARAMS];
    uint32_t     Utf8Cp;
    uint32_t     Utf8Min;
    uint16_t     ReplySize;
    uint16_t     OscSize;
    parser_state State;
    uint8_t      ParamCount;
    uint8_t      CsiPrefix;
    uint8_t      CsiIntermediate;
    uint8_t      Utf8Need;
    uint8_t      Charsets[4];
    uint8_t      CharsetTarget;
    uint8_t      ActiveCharset;

    uint32_t* Palette;
    uint8_t*  Reply;
    uint8_t*  Osc;
    uint16_t* RowMap[2];
    uint8_t*  Tabs;
};

static_assert(sizeof(cell_style) == 8);

enum backend_io_result
{
    BackendIoPending,
    BackendIoComplete,
    BackendIoDisconnected,
};

struct backend_snapshot
{
    shared_memchunk Shared;
    uint64_t        SessionListRevision;
    uint8_t         References;
    bool            Retired;
};

struct backend_session
{
    uint32_t Id;
    bool     Frozen;
    uint64_t Revision;
    screen   Screen;
    pty      Pty;

    uint32_t Pid;
    char     Name[SESSION_NAME_CAPACITY];
};

struct backend_search
{
    uint32_t  Revision;
    uint32_t  Scanned;
    uint32_t  Matches;
    uint32_t  HighlightCount;
    uint32_t  HighlightScanned;
    uint16_t  Size;
    bool      Found;
    uint64_t  HighlightStart;
    uint64_t  First;
    uint64_t  Last;
    uint8_t*  MatchesBits;
    uint32_t* MatchesBefore;
    uint8_t*  Text;
    uint8_t*  FoldedText;
    uint8_t*  Highlights;
};

#define BACKEND_CONNECTION_STOP (1u << 0)
#define BACKEND_CONNECTION_SUBSCRIBED (1u << 1)
#define BACKEND_CONNECTION_VIEW_CHANGED (1u << 2)
#define BACKEND_CONNECTION_INPUT_PENDING (1u << 3)

struct backend_connection
{
    term_command_buffer   Reply;
    snapshot_subscription Subscription;
    alloc                 SearchAlloc;
    uint64_t              MappedSnapshots;
    uint64_t              SnapshotAt;
    uint64_t              SnapshotAckAt;
    uint64_t              LastRequestAt;
    uint64_t              PublishedRevision;
    uint64_t              PublishedListRevision;
    uint32_t              Flags;
    uint32_t              SessionId;
    uint32_t              ScrollOffset;
    uint32_t              PublishedSession;
    uint32_t              PublishedOffset;
    uint32_t              CopySize;
    uint8_t               SnapshotSlot;
    uint8_t               PreviousSnapshotSlot;

    uint8_t*         CopyBytes;
    backend_session* Frozen;
    backend_search*  Search;
};

struct backend
{
    backend_transport  Transport;
    uint64_t           Generation;
    uint64_t           SessionListRevision;
    uint32_t           NextSessionId;
    uint32_t           FirstSession;
    bool               Stop;
    uint64_t           NamesAt;
    alloc              PtyAlloc;
    alloc              Scratch;
    backend_session*   Sessions[MAX_SESSIONS];
    uint32_t           Palette[CELL_COLOR_COUNT];
    uint32_t           Theme;
    bool               ThemeLoaded;
    char               SettingsDirectory[256];
    backend_connection Peers[MAX_CONNECTIONS];
    backend_snapshot   Snapshots[MAX_SNAPSHOTS];
};

struct snapshot_plan
{
    snapshot_header Header;
    backend_search* Search;

    backend_session* Sessions[MAX_SESSIONS];
};

static_assert(MAX_COLS <= UINT16_MAX && MAX_ROWS <= UINT16_MAX);
static_assert(MAX_SNAPSHOTS <= UINT8_MAX && 2 * MAX_CONNECTIONS <= UINT8_MAX);
static_assert(REPLY_CAPACITY <= UINT16_MAX && OSC_CAPACITY <= UINT16_MAX);
static_assert(MAX_CSI_PARAMS == 16);
static_assert(REQUEST_HEADER_SIZE + INPUT_CAPACITY <= UINT16_MAX);
static_assert(MAX_HISTORY_ROWS + MAX_ROWS <= UINT16_MAX);
