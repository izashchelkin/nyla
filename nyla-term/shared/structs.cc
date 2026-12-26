#define SET_FLAG(Flags, Bits, Enabled) ((Enabled) ? ((Flags) |= (Bits)) : ((Flags) &= ~(Bits)))

enum attr : uint32_t
{
    Attr_Bold = 1u << 0,
    Attr_Underline = 1u << 1,
    Attr_Reverse = 1u << 2,
    Attr_Dim = 1u << 3,
    Attr_Italic = 1u << 4,
    Attr_Strike = 1u << 5,
    Attr_Wide = 1u << 6,
    Attr_Continuation = 1u << 7,
    Attr_WrapPadding = 1u << 8,
    Attr_Invisible = 1u << 9,
};

enum cursor_style : uint8_t
{
    Cursor_BlinkingBlock = 0,
    Cursor_SteadyBlock = 1,
    Cursor_BlinkingUnderline = 2,
    Cursor_SteadyUnderline = 3,
    Cursor_BlinkingBar = 4,
    Cursor_SteadyBar = 5,
};

enum mouse_mode : uint8_t
{
    MouseMode_None = 0,
    MouseMode_X10 = 1,
    MouseMode_Normal = 2,
    MouseMode_ButtonEvent = 3,
    MouseMode_AnyEvent = 4,
};

enum mouse_format : uint8_t
{
    MouseFormat_Default = 0,
    MouseFormat_Utf8 = 1,
    MouseFormat_Sgr = 2,
    MouseFormat_Urxvt = 3,
};

struct decoded_cell
{
    uint32_t Codepoint;
    uint32_t Fg;
    uint32_t Bg;
    uint32_t Attrs;
};

struct compact_cell
{
    uint32_t Codepoint;
    uint16_t Attrs;
    uint16_t Colors[3];
};

#define CELL_DEFAULT_BG 256u
#define CELL_DEFAULT_FG 257u
#define CELL_SEARCH_BG 258u
#define CELL_SEARCH_CURRENT_BG 259u
#define CELL_STATUS_BG 260u
#define CELL_STATUS_FAIL_BG 261u
#define CELL_STATUS_INACTIVE_BG 262u
#define CELL_SELECTION_BG 263u
#define CELL_SEARCH_OUTLINE 264u
#define CELL_SEARCH_CURRENT_OUTLINE 265u
#define CELL_SCROLL_TRACK 266u
#define CELL_SCROLL_THUMB 267u
#define CELL_SCROLL_DRAG 268u
#define CELL_COLOR_COUNT 269u
#define THEME_COUNT 10u
#define CELL_STYLE_MASK (Attr_Bold | Attr_Underline | Attr_Reverse | \
    Attr_Dim | Attr_Italic | Attr_Strike)
#define CELL_WIDTH_MASK (Attr_Wide | Attr_Continuation | Attr_WrapPadding)
#define CELL_FLAG_MASK (CELL_STYLE_MASK | CELL_WIDTH_MASK | Attr_Invisible)
#define CELL_PACKED_FLAG_MASK ((1u << 9) - 1)
#define CELL_RGB (1u << 24)
#define CELL_RGB_MASK 0xffffffu
#define CELL_PACKED_RGB_PAIR (1u << 9)
#define CELL_PACKED_RGB_FG (1ull << 34)

static_assert(sizeof(decoded_cell) == 16);
static_assert(CELL_COLOR_COUNT <= 512);
static_assert(sizeof(compact_cell) == 12);

#define MAX_CONNECTIONS 16u
#define MAX_SNAPSHOTS (2u * MAX_CONNECTIONS + 1u)
#define MAX_COLS 1024u
#define MAX_ROWS 512u
#define MAX_HISTORY_ROWS 10000u
#define MAX_SESSIONS 256u
#define INPUT_CAPACITY 4096u
#define REQUEST_HEADER_SIZE 24u
#define MAX_COPY_SIZE (1u << 20)
#define KEEPALIVE_INTERVAL_US 5000000ull
#define KEEPALIVE_TIMEOUT_US 30000000ull

enum request_operation : uint32_t
{
    RequestSnapshot = 1,
    RequestInput,
    RequestResize,
    RequestStop,
    RequestCreateSession,
    RequestSelectSession,
    RequestKillSession,
    RequestCopySelection,
    RequestSubscribe,
    RequestAckSnapshot,
    RequestKeepalive,
    RequestSearchBegin,
    RequestSearch,
    RequestSearchEnd,
    RequestSearchOverview,
    RequestForegroundPid,
    RequestPalette,
};

enum response_status : uint32_t
{
    StatusOk,
    StatusInvalid,
    StatusBusy,
    StatusExited,
    StatusFailed,
    StatusSizeMismatch,
    StatusSnapshotReady,
};

#define SNAPSHOT_CURSOR_VISIBLE (1u << 0)
#define SNAPSHOT_ALT_SCREEN (1u << 1)
#define SNAPSHOT_APPLICATION_CURSOR (1u << 2)
#define SNAPSHOT_BRACKETED_PASTE (1u << 3)
#define SNAPSHOT_FOCUS_REPORTING (1u << 4)
#define SNAPSHOT_CHILD_EXITED (1u << 5)
#define SNAPSHOT_FROZEN (1u << 6)
#define SNAPSHOT_WIN32_INPUT (1u << 7)
#define SNAPSHOT_EXTRA_ROW (1u << 8)

typedef compact_cell snapshot_cell;

struct snapshot_session
{
    uint32_t Id;
    uint32_t Pid;
    uint32_t NameOffset;
    uint32_t NameSize;
};

struct snapshot_header
{
    uint64_t Generation;
    uint64_t SessionRevision;
    uint64_t HistorySequence;
    uint64_t HistoryEpoch;
    uint32_t Size;
    uint32_t SessionId;
    uint32_t Flags;
    uint32_t ScrollbackRows;
    uint32_t ScrollOffset;
    uint32_t SearchRevision;
    uint32_t NameOffset;
    uint16_t NameSize;
    uint16_t SessionCount;
    uint16_t Cols;
    uint16_t Rows;
    uint16_t CursorCol;
    uint16_t CursorRow;
    uint8_t  CursorStyle;
    uint8_t  MouseMode;
    uint8_t  MouseFormat;
    uint8_t  Theme;
};

#define SESSION_NAME_CAPACITY 128u
#define SNAPSHOT_CAPACITY ((uint32_t)(sizeof(snapshot_header) + MAX_SESSIONS * sizeof(snapshot_session) + \
    (MAX_ROWS + 1) + 7 + MAX_COLS * (MAX_ROWS + 1) * sizeof(snapshot_cell) + (MAX_SESSIONS + 1) * (SESSION_NAME_CAPACITY - 1)))

struct view_anchor
{
    uint64_t HistorySequence;
    uint64_t HistoryEpoch;
};

struct snapshot_subscription
{
    uint64_t    Interval;
    view_anchor Anchor;
};

struct copy_range
{
    uint64_t FirstRow;
    uint64_t LastRow;
    uint32_t FirstCol;
    uint32_t LastCol;
    uint64_t HistoryEpoch;
};

#define SEARCH_CAPACITY 256u
#define SEARCH_LOOKBEHIND (3u * SEARCH_CAPACITY)
#define SEARCH_OVERVIEW_BINS 512u
#define SEARCH_BATCH_SIZE 8192u

struct search_query
{
    uint64_t Start;
    uint32_t Scanned;
    uint32_t Backward;
    uint32_t Revision;
};

struct search_result
{
    uint64_t First;
    uint64_t Last;
    uint64_t Next;
    uint32_t Scanned;
    uint32_t Total;
    uint32_t Wrapped;
    uint32_t Found;
    uint32_t Index;
};

struct search_overview
{
    uint32_t Scanned;
    uint32_t Total;
    uint32_t Matches;
    uint8_t  Bins[SEARCH_OVERVIEW_BINS / 8];
    uint32_t Index;
};

struct request
{
    request_operation Operation;
    uint32_t          Size;
    uint32_t          Cols;
    uint32_t          Rows;
    uint32_t          ScrollOffset;
    uint32_t          SessionId;
    uint8_t*          Data;
};

struct response
{
    uint64_t        Generation;
    response_status Status;
    uint32_t        PayloadSize;
    uint32_t        SnapshotSlot;
    uint32_t        SessionId;
};

struct term_command_buffer
{
    alloc            Region;
    byteview         Body;
    shared_memchunk* Shared;
};

static_assert(sizeof(snapshot_cell) == 12);
static_assert(sizeof(snapshot_session) == 16);
static_assert(sizeof(snapshot_header) == 80);
static_assert(alignof(snapshot_header) == 8);
static_assert(offsetof(snapshot_header, Generation) == 0);
static_assert(offsetof(snapshot_header, Size) == 32);
static_assert(offsetof(snapshot_header, Cols) == 64);
static_assert(sizeof(view_anchor) == 16);
static_assert(sizeof(snapshot_subscription) == 24);
static_assert(sizeof(copy_range) == 32);
static_assert(offsetof(request, Data) == REQUEST_HEADER_SIZE);
static_assert(sizeof(request) == REQUEST_HEADER_SIZE + sizeof(uint8_t*));
static_assert(sizeof(response) == 24);
static_assert(sizeof(response) == REQUEST_HEADER_SIZE);

struct text_writer
{
    uint8_t* Data;
    uint32_t Capacity;
    uint32_t Size;
    uint32_t Trimmed;
    uint32_t Line;
};
