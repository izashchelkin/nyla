#include "shaders/system_load_layout.hlsli"

#include <linux/io_uring.h>

struct rect
{
    int32_t  X;
    int32_t  Y;
    uint32_t Width;
    uint32_t Height;
};

enum window_kind
{
    WindowKind_None = 0,
    WindowKind_Client,
    WindowKind_Popup,
    WindowKind_Child,
    WindowKind_Cursor,
    WindowKind_Panel,
    WindowKind_Lock,
};

enum binding_action
{
    Action_None = 0,
    Action_MoveStack,
    Action_MoveLocal,
    Action_MoveLocalUnzoom,
    Action_ActivatePrevious,
    Action_ToggleZoom,
    Action_ToggleFollow,
    Action_Resize,
    Action_ToggleCenterScroll,
    Action_Relayout,
    Action_ToggleMirror,
    Action_ToggleOverview,
};

enum binding_mod
{
    BindingMod_Super = 1 << 0,
    BindingMod_Alt = 1 << 1,
    BindingMod_Ctrl = 1 << 2,
    BindingMod_Shift = 1 << 3,
};

enum binding_command
{
    Command_None = 0,
    Command_Action,
    Command_Close,
    Command_Spawn,
    Command_Quit,
    Command_SwitchVt,
    Command_ToggleKeyboardLayout,
    Command_ToggleMenu,
    Command_MenuKey,
};

struct binding
{
    uint32_t Key;
    uint32_t Mods;
    uint32_t Command;
    uint32_t Action;
    int32_t  Arg;
    uint32_t Repeat;
    char     Program[64];
};

enum backbuffer_pool_kind
{
    BackbufferPoolKind_WaylandShm = 0,
    BackbufferPoolKind_Dmabuf,
};

#define DAMAGE_HISTORY 4
#define STALE_RECTS 8

#define MAX_TITLE 128

#define MAX_CAPTURE_SESSIONS 16
#define CAPTURE_DAMAGE_RECTS 16

#define MENU_ROWS 8
#define MENU_QUERY 1024
#define MENU_NAME 256

struct menu_view
{
    uint32_t Open;
    uint32_t Scanning;
    uint32_t Count;
    uint32_t MatchCount;
    uint32_t Rows;
    uint32_t Selected;
    uint32_t Cursor;
    char     Query[MENU_QUERY];
    char     Names[MENU_ROWS][MENU_NAME];
};

#define MAX_BACKBUFFER_POOLS 512
#define MAX_WINDOWS 256
#define MAX_CLIENTS 128
#define MAX_SLOTS 16
#define MAX_POPUPS 64

struct window_hit
{
    uint32_t Window;
    int32_t  X;
    int32_t  Y;
    rect     Visible;
};

struct dmabuf_format
{
    uint32_t Format;
    uint32_t Pad;
    uint64_t Modifier;
};

struct screen_info
{
    uint32_t Width;
    uint32_t Height;
    uint32_t Refresh;
    uint32_t MmWidth;
    uint32_t MmHeight;
    uint32_t Subpixel;
    uint32_t Scale120;
};

#define MAX_DMABUF_FORMATS 128

#define REPEAT_RATE 25
#define REPEAT_DELAY_MS 660
#define CLOSE_DEBOUNCE_MS 100
#define LOCK_RESPAWN_MS 1000
#define INPUT_DIRECTORY "/dev/input"

#define MAX_CONFIGURE_SIZE 16384

#define KMS_SUBPIXEL_HORIZONTAL_BGR 2
#define KMS_SUBPIXEL_VERTICAL_RGB 3
#define KMS_SUBPIXEL_VERTICAL_BGR 4
#define KMS_SUBPIXEL_NONE 5

#define MAX_CONNECTIONS 64
#define MAX_OBJECTS 8192
#define MAX_SERVER_OBJECTS 256
#define SERVER_ID 0xff000000u
#define CONNECTION_IN_SIZE 16384
#define CONNECTION_OUT_SIZE 32768
#define CONNECTION_MAX_FDS 28
#define MAX_MESSAGE_SIZE 4096
#define MAX_FRAME_CALLBACKS 8
#define MAX_REGION_RECTS 128
#define MAX_SYNC_TIMELINES 256
#define POOL_BACKBUFFERS 256

enum object_kind
{
    Object_None,
    Object_Display,
    Object_Registry,
    Object_Callback,
    Object_Compositor,
    Object_Window,
    Object_Region,
    Object_ChildManager,
    Object_Child,
    Object_Shm,
    Object_ShmPool,
    Object_Backbuffer,
    Object_WmBase,
    Object_PopupPlacement,
    Object_Shell,
    Object_Client,
    Object_Popup,
    Object_DecorationManager,
    Object_Decoration,
    Object_KdeDecorationManager,
    Object_KdeDecoration,
    Object_Viewporter,
    Object_Viewport,
    Object_SyncManager,
    Object_SyncTimeline,
    Object_SyncSurface,
    Object_Presentation,
    Object_Feedback,
    Object_LogicalScreenManager,
    Object_LogicalScreen,
    Object_Screen,
    Object_PanelManager,
    Object_Panel,
    Object_LockManager,
    Object_Lock,
    Object_LockWindow,
    Object_Input,
    Object_Pointer,
    Object_Keyboard,
    Object_DataManager,
    Object_DataSource,
    Object_DataDevice,
    Object_DataOffer,
    Object_PrimaryManager,
    Object_PrimarySource,
    Object_PrimaryDevice,
    Object_PrimaryOffer,
    Object_ControlManager,
    Object_ControlSource,
    Object_ControlDevice,
    Object_ControlOffer,
    Object_Dmabuf,
    Object_DmabufParams,
    Object_DmabufFeedback,
    Object_CaptureManager,
    Object_CaptureSession,
    Object_CaptureFrame,
    Object_CursorSession,
    Object_ScreenSourceManager,
    Object_CaptureSource,
    Object_ActivationManager,
    Object_ActivationToken,
    Object_CursorShapeManager,
    Object_CursorShapeDevice,
};

enum io_uring_event
{
    IoUringEvent_None = 0,
    IoUringEvent_Gpu,
    IoUringEvent_Kms,
    IoUringEvent_KmsSignals,
    IoUringEvent_KmsHotplug,
    IoUringEvent_Signals,
    IoUringEvent_Input,
    IoUringEvent_InputDirectory,
    IoUringEvent_Accept,
    IoUringEvent_Receive,
    IoUringEvent_Send,
    IoUringEvent_SyncWait,
    IoUringEvent_Hangup,
    IoUringEvent_MenuProbe,
};

enum io_uring_request
{
    IoUringRequest_None = 0,
    IoUringRequest_Pending,
    IoUringRequest_Done,
};

#define IO_URING_ENTRIES 512

struct io_uring
{
    int      Fd;
    uint32_t EnterFlags;
    uint32_t Tail;
    uint32_t Watched;
    uint32_t Ready;
    bool     Reaped;

    uint32_t*     SubmitHead;
    uint32_t*     SubmitTail;
    uint32_t*     SubmitFlags;
    io_uring_sqe* SubmitEntries;
    uint32_t      SubmitCount;

    uint32_t*     CompleteHead;
    uint32_t*     CompleteTail;
    io_uring_cqe* CompleteEntries;
    uint32_t      CompleteMask;
};

struct connection
{
    bool     Used;
    bool     Failed;
    uint8_t  OutFdCount;
    uint8_t  InFdCount;
    uint16_t Top;
    uint16_t ServerTop;
    uint16_t OutSize;
    uint16_t InStart;
    uint16_t InSize;
    int      Fd;
    pid_t    Pid;
    int      SyncWaitFd;
    uint32_t SyncWaitWindow;
    uint32_t ImportWindow;

    uint8_t  Receive;
    uint8_t  Send;
    uint8_t  SyncWait;
    uint8_t  Hangup;
    uint8_t  SendFds;
    int32_t  Received;
    int32_t  Sent;
    iovec    InVector;
    iovec    OutVector;
    msghdr   InHeader;
    msghdr   OutHeader;

    alignas(cmsghdr) uint8_t InControl[CMSG_SPACE(sizeof(int) * CONNECTION_MAX_FDS)];
    alignas(cmsghdr) uint8_t OutControl[CMSG_SPACE(sizeof(int) * CONNECTION_MAX_FDS)];

    int      OutFds[CONNECTION_MAX_FDS];
    int      InFds[CONNECTION_MAX_FDS * 4];
    void*    Datas[MAX_OBJECTS + MAX_SERVER_OBJECTS];
    uint8_t  Kinds[MAX_OBJECTS + MAX_SERVER_OBJECTS];
    uint8_t  Versions[MAX_OBJECTS + MAX_SERVER_OBJECTS];
    uint8_t  Out[CONNECTION_OUT_SIZE];
    uint8_t  In[CONNECTION_IN_SIZE];
};

struct wayland_message
{
    uint8_t* At;
    uint8_t* End;
    uint32_t Object;
    uint16_t Opcode;
};

struct global
{
    const char* Interface;
    uint8_t     Version;
    uint8_t     Kind;
};

struct sync_timeline
{
    uint16_t Refs;
    uint32_t Handle;
};

struct sync_point
{
    sync_timeline* Timeline;
    uint64_t       Point;
};

struct backbuffer_pool
{
    uint32_t           Handle;
    int                Fd;
    uint16_t           Refs;
    uint16_t           BackbuffersCount;
    struct backbuffer* Backbuffers;
    uint32_t           Size;
    uint32_t           Kind;
    uint32_t           Format;
    uint32_t           Width;
    uint32_t           Height;
    uint32_t           Offset;
    uint32_t           Stride;
    uint64_t           Modifier;

    uint8_t*                 Data;
    uint8_t*                 Writable;
    uint64_t                 Mapped;
    volatile sig_atomic_t    Faulted;
    bool                     Imported;
    bool                     ScanoutTried;
    uint32_t                 ScanoutFb;
    rhi_texture              Texture;
    rhi_sampled_texture_view Sampled;
};

struct backbuffer
{
    connection* Connection;
    uint32_t    Id;
    uint32_t    Offset;
    uint32_t    Width;
    uint32_t    Height;
    uint32_t    Stride;
    uint32_t    Format;
    sync_point  Release;

    backbuffer_pool* Pool;

#define BACKBUFFER_RELEASE_PENDING (1u << 0)
    uint8_t Flags;
};

struct dmabuf_params
{
    bool     Used;
    bool     Added;
    bool     Consumed;
    int      Fd;
    uint32_t Offset;
    uint32_t Stride;
    uint64_t Modifier;
};

struct region_rect
{
    rect Rect;
    bool Subtract;
};

struct surface_region
{
    bool        Set;
    uint8_t     RectCount;
    region_rect Rects[MAX_REGION_RECTS];
};

struct region
{
    bool        Used;
    uint8_t     RectCount;
    region_rect Rects[MAX_REGION_RECTS];
};

struct panel_properties
{
    uint32_t Width;
    uint32_t Height;
    uint32_t Anchor;
    uint32_t Depth;
    uint32_t Keyboard;
    int32_t  ExclusiveZone;
    int32_t  Margin[4];
};

struct window_placement
{
    uint32_t Handle;
    int32_t  X;
    int32_t  Y;
    rect     Visible;
    uint32_t Width;
    uint32_t Height;
    uint32_t LogicalWidth;
    uint32_t LogicalHeight;
    float    Source[4];
};

struct window_render
{
    bool    Positioned;
    int32_t X;
    int32_t Y;

    bool                     Placed;
    bool                     Drawn;
    rhi_texture              Texture;
    rhi_sampled_texture_view Sampled;
    uint32_t                 TextureWidth;
    uint32_t                 TextureHeight;
    uint32_t                 TextureScale;
    uint32_t                 TextureContent;
    float                    TextureSource[4];
    rect                     Stale[STALE_RECTS];
    uint32_t                 StaleCount;
    window_placement         Placement;

    bool             Shown;
    uint32_t         ShownContent;
    window_placement ShownPlacement;
};

struct surface_window
{
    uint32_t        Handle;
    uint32_t        Kind;
    connection*     Connection;
    uint16_t        Id;
    uint16_t        ChildId;
    surface_window* Parent;

    bool     Mapped;
    bool     Opaque;
    bool     SourceSet;
    uint32_t Content;
    uint32_t BackbufferPool;
    uint32_t Offset;
    uint32_t Width;
    uint32_t Height;
    uint32_t Stride;
    int32_t  Scale;
    int32_t  SubX;
    int32_t  SubY;
    int32_t  SubZ;
    rect     Geometry;
    float    Source[4];
    int32_t  DestWidth;
    int32_t  DestHeight;
    rect     Damage[DAMAGE_HISTORY];

    window_render Render;
    uint32_t      PresentFrame;
    uint32_t      PresentContent;

    uint16_t         PanelId;
    panel_properties PendingPanel;
    panel_properties Panel;
    uint32_t         PanelSerial;
    uint32_t         PanelAck;
    uint32_t         PanelConfiguredWidth;
    uint32_t         PanelConfiguredHeight;
    bool             PanelCommitted;

    uint16_t LockId;
    uint32_t LockSerial;
    uint32_t LockAck;
    uint32_t LockWidth;
    uint32_t LockHeight;
    uint32_t LockAckWidth;
    uint32_t LockAckHeight;

    uint16_t       ShellId;
    uint16_t       Client;
    uint16_t       Popup;
    bool           ConfigureAcked;
    bool           InitialCommitDone;
    uint32_t       ConfigureSerial;
    rect           PendingGeometry;
    bool           InputPending;
    surface_region PendingInput;
    surface_region Input;
    bool           OpaquePending;
    surface_region PendingOpaque;
    surface_region OpaqueRegion;
    bool           OpaqueCovers;
    uint32_t       OpaqueWidth;
    uint32_t       OpaqueHeight;

    backbuffer* PendingBackbuffer;
    bool        PendingAttach;
    int32_t     PendingScale;
    rect        PendingWindowDamage;
    rect        PendingBackbufferDamage;
    uint8_t     PendingFrameCount;
    uint8_t     PendingFeedbackCount;
    uint16_t    PendingFrames[MAX_FRAME_CALLBACKS];
    uint16_t    PendingFeedbacks[MAX_FRAME_CALLBACKS];

    backbuffer* Backbuffer;
    bool        BackbufferOpaque;
    uint8_t     FrameCount;
    uint8_t     FeedbackCount;
    uint16_t    Frames[MAX_FRAME_CALLBACKS];
    uint16_t    Feedbacks[MAX_FRAME_CALLBACKS];

    uint16_t ViewportId;
    bool     PendingSourceSet;
    float    PendingSource[4];
    int32_t  PendingDestWidth;
    int32_t  PendingDestHeight;

    uint16_t   SyncId;
    sync_point PendingAcquire;
    sync_point PendingRelease;
};

struct client
{
    uint32_t        Handle;
    uint32_t        Parent;
    surface_window* Window;
    connection*     Connection;
    uint16_t        Id;
    uint16_t        DecorationId;
    bool            Fullscreen;
    bool            Configured;
    bool            ConfiguredActivated;
    bool            ConfiguredZoomed;
    bool            ConfiguredSuspended;
    uint32_t        ConfiguredWidth;
    uint32_t        ConfiguredHeight;
    uint32_t        MaxWidth;
    uint32_t        MaxHeight;
    uint32_t        KeyboardGroup;
    char            Title[MAX_TITLE];
    char            AppId[64];
};

struct popup_placement
{
    bool     Used;
    int32_t  Width;
    int32_t  Height;
    rect     Anchor;
    uint32_t AnchorEdge;
    uint32_t Gravity;
    int32_t  OffsetX;
    int32_t  OffsetY;
};

struct popup
{
    uint32_t        Handle;
    surface_window* Window;
    surface_window* Parent;
    connection*     Connection;
    uint16_t        Id;
    uint32_t        GrabOrder;
    rect            Rect;
};

enum selection_kind
{
    Selection_Clipboard,
    Selection_Primary,
    Selection_Count,
};

enum source_protocol
{
    SourceProtocol_Data,
    SourceProtocol_Primary,
    SourceProtocol_Control,
};

#define SOURCE_MIMES_SIZE 4096

struct data_source
{
    bool        Used;
    bool        Set;
    uint16_t    Generation;
    uint32_t    Protocol;
    uint32_t    Kind;
    connection* Connection;
    uint16_t    Id;
    uint32_t    MimesSize;
    char        Mimes[SOURCE_MIMES_SIZE];
};

struct selection
{
    uint32_t Source;
};

enum capture_status
{
    CaptureStatus_Failed = 0,
    CaptureStatus_Constraints,
    CaptureStatus_Ready,
};

struct capture_session
{
    connection* Connection;
    uint16_t    Id;
    uint32_t    Width;
    uint32_t    Height;
    bool        Cursor;

    uint16_t         FrameId;
    bool             Captured;
    backbuffer*      Backbuffer;
    backbuffer_pool* Pool;
    uint32_t         Offset;
    uint32_t         Stride;
    uint32_t         BackbufferDamageCount;
    rect             BackbufferDamage[CAPTURE_DAMAGE_RECTS];

    bool     Tracked;
    uint32_t DamageCount;
    rect     Damage[CAPTURE_DAMAGE_RECTS];
    bool     Pending;
    uint8_t  Status;
};

struct session_lock
{
    bool        Active;
    bool        Sent;
    bool        Replacement;
    bool        Cancelled;
    uint32_t    Serial;
    uint32_t    Count;
    uint32_t    Shown;
    connection* Connection;
    uint16_t    Id;
    surface_window*     Window;
    uint64_t    SpawnMs;
};

#define MAX_PRESSED_KEYS 64

struct input_device
{
    char             Name[32];
    libinput_device* Device;
};

struct keyboard
{
    uint32_t    Focus;
    connection* LeftConnection;
    uint32_t    LeftSerial;

    xkb_keymap*     Keymap;
    xkb_state*      State;
    int             KeymapFd;
    uint32_t        KeymapSize;
    xkb_mod_index_t ModSuper;
    xkb_mod_index_t ModAlt;
    xkb_mod_index_t ModCtrl;
    xkb_mod_index_t ModShift;
    uint32_t        Depressed;
    uint32_t        Latched;
    uint32_t        Locked;
    uint32_t        Group;

    uint32_t Pressed[MAX_PRESSED_KEYS];
    uint32_t PressedCount;
    uint8_t  Consumed[(KEY_CNT + 7) / 8];

    uint64_t RepeatAt;
    binding  RepeatBinding;
    uint32_t RepeatKey;
    uint64_t LastCloseMs;
};

#define MENU_MAX_ITEMS 65536
#define MENU_TEXT_CAPACITY (16 << 20)
#define MENU_PATH_CAPACITY 4096
#define MENU_PROBES 256
#define MENU_DEFAULT_PATH "/usr/local/bin:/usr/bin:/bin"

struct menu_item
{
    char*    Name;
    char*    Path;
    uint32_t Order;
};

struct menu_probe
{
    struct statx Info;
    char*        Name;
    char*        Path;
    uint32_t     Order;
    uint32_t     Scan;
    int32_t      Result;
    uint8_t      State;
};

struct menu
{
    alloc              Text;
    menu_item*         Items;
    uint32_t*          Matches;
    uint32_t           Count;
    uint32_t           MatchCount;
    uint32_t           Selected;
    uint32_t           Scroll;
    uint32_t           Cursor;
    bool               Open;
    bool               Scanning;
    bool               LaunchPending;
    uint32_t           Scan;
    uint32_t           Seen;
    uint32_t           Probing;
    menu_probe*        Probes;
    char*              SearchAt;
    DIR*               Dir;
    xkb_compose_state* Compose;
    char               Query[MENU_QUERY];
    char               Directory[MENU_PATH_CAPACITY];
};

struct pointer
{
    uint32_t Focus;
    int32_t  OriginX;
    int32_t  OriginY;
    bool     Dirty;

    bool     Known;
    double   X;
    double   Y;
    uint32_t Time;
    uint32_t ButtonsDown;

    uint32_t CursorWindow;
    uint32_t CursorPicture;
    int32_t  HotspotX;
    int32_t  HotspotY;
    bool     CursorHidden;
};

#define BAR_HEIGHT 50
#define STACK_COUNT 9

#define STACK_FLAG_ZOOM (1 << 0)
#define STACK_FLAG_CENTER_SCROLL (1 << 1)

#define BASE_CLIENT_WIDTH 1280

#define COLOR_NONE 0x000000
#define COLOR_ACTIVE 0x95A3B3
#define COLOR_ACTIVE_FOLLOW 0x84DCC6

#define LAYOUT_GAP 20
#define BORDER_WIDTH 2
#define RENDER_PAUSE_NS 40'000'000ull

struct client_stack
{
    uint16_t Flags;
    uint16_t ActiveClient;
    int32_t  ScrollOffset;
    uint16_t Clients[64];
    uint32_t ClientsCount;
};

struct layout_client
{
    bool     Used;
    bool     Visible;
    bool     Zoomed;
    uint8_t  TierIndex;
    uint32_t MaxWidth;
    uint32_t MaxHeight;
    rect     Bounds;
};

struct window_slot
{
    pid_t       Pid;
    const char* Program;
};

struct layout
{
    client_stack  Stacks[STACK_COUNT];
    layout_client Clients[MAX_CLIENTS + MAX_SLOTS];
    window_slot   Slots[MAX_SLOTS];
    uint32_t      SlotsCount;
    uint8_t       ActiveStackIndex;
    bool          Follow;
    bool          HoldScroll;
    uint16_t      PreviousClient;
    uint32_t      Tiers[4];
    rect          Monitor;
    uint32_t      BarHeight;
};

#define OVERVIEW_GAP 16
#define OVERVIEW_BORDER 3
#define OVERVIEW_SELECTION 6

struct overview
{
    bool Open;
    rect Thumbs[MAX_CLIENTS + MAX_SLOTS];
};

struct overview_view
{
    bool     Open;
    bool     Follow;
    uint16_t Selected;
    uint8_t  Stacks[MAX_CLIENTS + MAX_SLOTS];
    rect     Thumbs[MAX_CLIENTS + MAX_SLOTS];
};

struct bar_view
{
    bool     Shown;
    bool     Follow;
    bool     BatteryCharging;
    bool     BatteryDischarging;
    float    BatteryCharge;
    uint32_t Background;
    uint32_t ActiveStack;
    uint32_t UsedStacks;
    uint32_t KeyboardGroup;
    uint64_t SystemLoadCount;
    char     Clock[32];
    char     Title[MAX_TITLE];
};

#define DISPLAY_MIRRORS 2
#define CRTC_MASK_BITS 32

struct display_connector
{
    uint32_t           Id;
    uint32_t           Crtcs;
    uint32_t           CurrentCrtc;
    uint32_t           MmWidth;
    uint32_t           MmHeight;
    uint32_t           Subpixel;
    bool               Internal;
    uint32_t           ModesCount;
    drm_mode_modeinfo* Modes;
};

struct display_assignment
{
    uint32_t          Connector;
    uint32_t          CrtcIndex;
    drm_mode_modeinfo Mode;
};

struct display_plan
{
    uint32_t           Count;
    display_assignment Assignments[DISPLAY_MIRRORS];
    screen_info        Screen;
};

#define SCREEN_FORMAT B8G8R8A8_sRGB
#define CLIENT_FORMAT B8G8R8A8_UNORM

#define KMS_BUFFERS 2
#define KMS_ACQUIRE_RETRY_MS 20
#define KMS_RELEASE_SIGNAL SIGUSR1
#define KMS_ACQUIRE_SIGNAL SIGUSR2
#define KMS_CONNECTORS 32
#define KMS_FORMAT DRM_FORMAT_XRGB8888
#define KMS_PLANE_PRIMARY 1

#define CURSOR_SIZE 256
#define KMS_CURSOR_BUFFERS 2
#define KMS_CURSOR_MAX 256
#define KMS_VBLANK_VALID_NS 1000000000
#define KMS_VBLANK_FRESH_NS 100000000
#define KMS_FLIP_LATCH_NS 175000
#define BAR_COLOR 0x1A1A1A
#define BAR_TITLE_COLOR 0xE6E6E6

enum cursor_picture_kind
{
    CursorPicture_Arrow,
    CursorPicture_Help,
    CursorPicture_Hand,
    CursorPicture_Progress,
    CursorPicture_Wait,
    CursorPicture_Cross,
    CursorPicture_Text,
    CursorPicture_VerticalText,
    CursorPicture_Copy,
    CursorPicture_Move,
    CursorPicture_NotAllowed,
    CursorPicture_Grab,
    CursorPicture_Grabbing,
    CursorPicture_ResizeHorizontal,
    CursorPicture_ResizeVertical,
    CursorPicture_ResizeRising,
    CursorPicture_ResizeFalling,
    CursorPicture_Column,
    CursorPicture_Row,
    CursorPicture_ZoomIn,
    CursorPicture_ZoomOut,
    CursorPicture_Count,
};

#define CURSOR_PICTURE_ROWS 24

struct cursor_picture
{
    int32_t     HotspotX;
    int32_t     HotspotY;
    const char* Rows[CURSOR_PICTURE_ROWS];
};

struct cursor_plane_image
{
    uint32_t Window;
    uint32_t Content;
    int32_t  HotspotX;
    int32_t  HotspotY;
    uint32_t Scale;
    uint32_t Screen;
    uint32_t Hidden;
};

struct system_load_sample
{
    float4 A;
    float4 B;
    float4 C;
    float4 D;
};

#define SYSTEM_LOAD_APP "system"
#define SYSTEM_LOAD_NONE UINT32_MAX

enum system_load_value
{
    SystemLoad_CpuUser,
    SystemLoad_CpuNice,
    SystemLoad_CpuSystem,
    SystemLoad_MemoryUsed,
    SystemLoad_MemoryCache,
    SystemLoad_Pressures,
    SystemLoad_BatteryCharge = SystemLoad_Pressures + SYSTEM_LOAD_PRESSURES * 2,
    SystemLoad_BatteryCharging,
    SystemLoad_BatteryDischarging,
    SystemLoad_DiskRead,
    SystemLoad_DiskWritten,
    SystemLoad_NetworkReceived,
    SystemLoad_NetworkSent,
    SystemLoad_Count,
};

struct system_load
{
    char         Path[METRICS_PATH_CAPACITY];
    metrics_ring Ring;
    uint64_t     Read;
    uint32_t     SeriesCount;
    uint32_t     Fields[METRICS_RING_SERIES_CAPACITY];
    int64_t      Values[SystemLoad_Count];

    uint64_t BatteryAt;
    float    BatteryCharge;
    bool     BatteryCharging;
    bool     BatteryDischarging;

    uint32_t           Head;
    uint64_t           Count;
    system_load_sample Samples[SYSTEM_LOAD_HISTORY];
};

struct system_load_draw
{
    float2   OutputSize;
    float2   Origin;
    float    Scale;
    float    ColumnWidth;
    float    Gap;
    float    PressureHeight;
    float    PressureGap;
    float    Height;
    uint32_t Head;
};

#define BAR_FONT_SLOTS 2

enum frame_stage
{
    FrameStage_None = 0,
    FrameStage_Upload,
    FrameStage_Gpu,
    FrameStage_Capture,
    FrameStage_Flip,
};

enum frame_copy_kind
{
    FrameCopy_Raw,
    FrameCopy_Scaled,
    FrameCopy_Shrunk,
};

#define SHRINK_TAPS 4

struct frame_copy
{
    uint8_t  Kind;
    uint8_t  Taps;
    uint32_t Width;
    uint32_t Height;
    uint32_t Row;
    uint32_t SourcePitch;
    uint32_t TargetPitch;
    uint8_t* Source;
    uint8_t* Target;

    uint32_t SourceWidth;
    uint32_t SourceHeight;
    float    Scale;
    float    OffsetX;
    float    OffsetY;
    float    SourceX;
    float    SourceY;
    float    StepX;
    float    StepY;
};

#define PAGE_TABLE_SPAN (2ull << 20)
#define FRAME_COPIES 2048

enum background_work
{
    BackgroundWork_None = 0,
    BackgroundWork_Import,
    BackgroundWork_Scan,
    BackgroundWork_Sort,
    BackgroundWork_FreeTexture,
    BackgroundWork_Unmap,
    BackgroundWork_Count,
};

struct kms_flip
{
    uint64_t QueuedNs;
    uint64_t ReceivedNs;
    uint64_t CompletedNs;
    bool     Direct;
    bool     Modeset;
};

struct kms
{
    int          Fd;
    gbm_device*  Device;
    int          Tty;
    int          Signals;
    int          HotplugFd;
    int          KeyboardMode;
    bool         Active;
    bool         Modeset;
    bool         FlipPending;
    bool         Mirror;
    bool         ToggleMirror;
    bool         Hotplug;
    uint32_t     SwitchVt;
    bool         Connected;
    uint32_t     PendingFlips;
    uint64_t     FlipStarted;
    uint64_t     Topology;
    bool         TopologyKnown;
    uint32_t     Crtcs[CRTC_MASK_BITS];
    uint32_t     CrtcsCount;
    display_plan Plan;
    gbm_bo*      Buffers[KMS_BUFFERS];
    uint64_t     Generation;
    uint64_t     AcquireAt;

    uint32_t          Connector;
    uint32_t          Crtc;
    drm_mode_modeinfo Mode;
    uint32_t          Refresh;
    uint32_t          MmWidth;
    uint32_t          MmHeight;
    uint32_t          Subpixel;

    uint64_t Modifiers[64];
    uint32_t ModifiersCount;
    uint32_t Framebuffers[KMS_BUFFERS];
    uint32_t CrtcIndex;

    kms_flip Flip;
    uint64_t LandedNs;
    uint64_t LandedFrame;

    uint32_t  CursorWidth;
    uint32_t  CursorHeight;
    uint32_t  CursorHandles[KMS_CURSOR_BUFFERS];
    uint32_t* CursorPixels[KMS_CURSOR_BUFFERS];
    uint32_t  CursorShown;
    bool      CursorFailed;
    bool      CursorStale;
    uint64_t  VblankNs;
};

struct frame_clock
{
    uint64_t RefreshNs;
    uint64_t BlankingUs;
    uint64_t VblankAt;
    uint64_t LandedAt;
    uint64_t LandedFrame;

    uint64_t PlannedAt;
    uint64_t StartAt;
    uint64_t TargetAt;
    uint64_t DeadlineAt;
    bool     Unpaced;

    uint64_t Submitted;
    uint64_t SubmitAt;
    uint64_t SubmitTargetAt;

    uint64_t WakeUs;
    uint64_t CpuUs;
    uint64_t GpuUs;
    uint64_t ExtraUs;
};

struct wm_metrics
{
    metrics  Handle;
    uint32_t Composited;
    uint32_t Scanout;
    uint32_t PresentFailed;
    uint32_t Modesets;
    uint32_t RenderLate;
    uint32_t RenderEarly;
    uint32_t RenderOvertaken;
    uint32_t RenderWork;
    uint32_t LoopSlow;
    uint32_t Launch;
    uint32_t FlipMissed;
    uint32_t FlipIntervalRef;
    uint32_t FlipCompose;
    uint32_t FlipDirect;
    uint32_t FlipModeset;
    uint32_t FlipQueued;
    uint32_t FlipReceived;
    uint32_t FlipFeedback;
    uint32_t FlipFallback;
};

struct wm
{
    uint16_t Generation;
    uint32_t Serial;
    int      SignalFd;
    uint64_t ClockAt;
    io_uring IoUring;
    alloc    Scratch;

    int            ListenFd;
    int            ListenLockFd;
    uint32_t       GlobalsEnabled;
    connection*    Connections;
    wayland_buffer WaylandCmd;

    surface_window  Windows[MAX_WINDOWS];
    uint32_t        WindowsCount;
    region          Regions[256];
    client          Clients[MAX_CLIENTS];
    popup           Popups[MAX_POPUPS];
    popup_placement PopupPlacements[64];
    uint32_t        PopupGrabOrder;
    session_lock    Lock;

    backbuffer_pool BackbufferPools[MAX_BACKBUFFER_POOLS];
    uint32_t        DeadPools;

    int           DmabufTableFd;
    uint32_t      DmabufFormatsCount;
    dmabuf_format DmabufFormats[MAX_DMABUF_FORMATS];
    bool          DmabufScanout[MAX_DMABUF_FORMATS];
    dev_t         DmabufDevice;
    dmabuf_params DmabufParams[64];

    int           SyncDrmFd;
    sync_timeline SyncTimelines[MAX_SYNC_TIMELINES];

    libinput*    Libinput;
    int          InputInotify;
    bool         InputSuspended;
    input_device InputDevices[64];
    keyboard     Keyboard;
    pointer      Pointer;
    menu         Menu;
    kms          Kms;
    wm_metrics   Metrics;
    frame_clock  FrameClock;

    data_source Sources[64];
    selection   Selections[Selection_Count];

    capture_session CaptureSessions[MAX_CAPTURE_SESSIONS];

    bool LayoutDirty;
    bool RenderDirty;

    layout      Layout;
    overview    Overview;
    screen_info Screen;
    uint32_t    LogicalWidth;
    uint32_t    LogicalHeight;

    uint16_t   Order[MAX_WINDOWS];
    uint32_t   OrderCount;
    window_hit Hits[MAX_WINDOWS];
    uint32_t   HitsCount;

    rect          FrameDamage[32];
    uint32_t      FrameDamageCount;
    rect          ScreenDamage[32];
    uint32_t      ScreenDamageCount;
    rect          CursorDamage[2];
    uint32_t      CursorDamageCount;
    bar_view      UiShownBar;
    rect          UiShownBorder;
    rect          UiShownSlots[MAX_SLOTS];
    uint32_t      UiShownBorderColor;
    menu_view     UiShownMenu;
    overview_view UiShownOverview;

    uint32_t Frame;
    uint8_t  Stage;
    int      GpuFence;
    uint32_t GpuFenceTag;
    bool     GpuFenceWatched;
    uint64_t WorkAt;
    uint64_t SubmitDueNs;
    uint64_t GpuDueNs;
    uint64_t RenderedNs;
    uint64_t RenderAt;
    bool     RenderScheduled;
    uint32_t PendingLock;
    uint32_t ScanoutShown;
    uint32_t ScanoutPending;

    frame_copy Copies[FRAME_COPIES];
    uint32_t   CopiesCount;
    uint32_t   CopiesDone;
    float      CopyByteNs;

    uint64_t BackgroundNs[BackgroundWork_Count];
    uint32_t BackgroundFrame;

    int32_t                  CursorX;
    int32_t                  CursorY;
    rhi_texture              CursorTexture;
    rhi_sampled_texture_view CursorView;
    bool                     CursorReady;
    uint32_t                 CursorShown;
    uint32_t                 CursorShownContent;
    uint32_t                 CursorWidth;
    uint32_t                 CursorHeight;
    bool                     CursorDrawn;
    rect                     CursorDrawnRect;
    uint32_t                 CursorDrawnWindow;
    uint32_t                 CursorDrawnContent;

    bool               CursorOnPlane;
    bool               CursorPlaneKnown;
    bool               CursorPlaneFits;
    bool               CursorPlaneSet;
    cursor_plane_image CursorPlaneImage;
    uint32_t           CursorPlaneBuffer;
    int32_t            CursorPlaneHotspotX;
    int32_t            CursorPlaneHotspotY;
    bool               CursorScheduled;
    uint64_t           CursorAt;
    uint64_t           CursorCostNs;

    rhi_texture            Outputs[KMS_BUFFERS];
    rhi_render_target_view OutputViews[KMS_BUFFERS];
    uint32_t               OutputsCount;
    uint32_t               OutputIndex;
    rhi_buffer             Readback;
    uint8_t*               ReadbackData;
    rhi_buffer             ReadbackBare;
    uint8_t*               ReadbackBareData;
    rhi_buffer             Staging;
    uint8_t*               StagingData;
    uint64_t               StagingSize;
    uint64_t               StagingUsed;
    uint64_t               ScreenUploaded;

    rhi_shader            WindowVertexShader;
    rhi_shader            WindowPixelShader;
    rhi_graphics_pipeline WindowPipeline;
    rhi_sampler           Sampler;
    ui_context            Ui;
    ui_pack_font          BarFonts[BAR_FONT_SLOTS];
    uint32_t              BarFontCount;
    ui_pack_font*         BarFont;

    system_load           SystemLoad;
    rhi_shader            SystemLoadVertexShader;
    rhi_shader            SystemLoadPixelShader;
    rhi_graphics_pipeline SystemLoadPipeline;
    rhi_buffer            SystemLoadSamples;
    uint64_t              SystemLoadUploaded;
    bool                  SystemLoadShown;
    system_load_draw      SystemLoadDraw;
};

struct window_draw
{
    float4   Dst;
    float4   UV;
    float2   OutputSize;
    uint32_t TextureIndex;
    uint32_t SamplerIndex;
    uint32_t Opaque;
    uint32_t Taps;
};
