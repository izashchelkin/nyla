#define WAYLAND_EVENTS_CAPACITY 256
#define WAYLAND_OUTPUTS_CAPACITY 8
#define WAYLAND_SENDS_CAPACITY 8
#define WAYLAND_SELECTIONS 2
#define WAYLAND_PRESENT_BUFFERS 3
#define WAYLAND_MODIFIERS_CAPACITY 64

struct wayland_output
{
    uint32_t Id;
    uint32_t Name;
    int32_t  MmWidth;
    int32_t  Subpixel;
    int32_t  Width;
    int32_t  Height;
    int32_t  Refresh;
    int32_t  Scale;
};

struct wayland_mods
{
    uint32_t Depressed;
    uint32_t Latched;
    uint32_t Locked;
    uint32_t Group;
};

struct wayland_send
{
    int      Fd;
    uint32_t Selection;
    uint32_t Offset;
    uint64_t Deadline;
};

struct wayland_clipboard
{
    uint8_t      Bytes[WAYLAND_SELECTIONS][WINDOW_CLIPBOARD_CAPACITY];
    uint32_t     Size[WAYLAND_SELECTIONS];
    wayland_send Sends[WAYLAND_SENDS_CAPACITY];
    int          PasteFd;
    uint64_t     PasteDeadline;
};

struct win_state
{
    window_config          Config;
    bool                   Opened;
    window_cursor          Cursor;
    window_clipboard_data* ClipboardData;
    wayland_buffer         WaylandCmd;
    wayland                Conn;
    uint32_t               Registry;
    uint32_t               Compositor;
    uint32_t               WmBase;
    uint32_t               Seat;
    uint32_t               Keyboard;
    uint32_t               Pointer;
    uint32_t               CursorManager;
    uint32_t               CursorDevice;
    uint32_t               EnterSerial;
    uint32_t               Surface;
    uint32_t               XdgSurface;
    uint32_t               Toplevel;
    uint32_t               Dmabuf;
    uint32_t               Presentation;

    wayland_output Outputs[WAYLAND_OUTPUTS_CAPACITY];
    uint32_t       OutputsCount;
    uint32_t       Entered;

    uint32_t Width;
    uint32_t Height;
    uint32_t BufferScale;
    uint32_t LogicalWidth;
    uint32_t LogicalHeight;
    uint32_t PendingWidth;
    uint32_t PendingHeight;
    bool     PendingFullscreen;
    bool     PendingSuspended;
    bool     Configured;
    bool     Fullscreen;
    bool     Suspended;
    bool     Failed;

    xkb_context* XkbCtx;
    xkb_keymap*  XkbKeymap;
    xkb_state*   XkbState;
    wayland_mods Mods;
    uint32_t     KeyCodes[KEY_COUNT];
    bool         KeysDown[256];

    int32_t  RepeatRate;
    int32_t  RepeatDelay;
    uint32_t RepeatKeycode;
    uint64_t RepeatAt;

    int32_t  PointerX;
    int32_t  PointerY;
    uint32_t Buttons;
    uint32_t AxisSource;
    int32_t  Wheel;
    double   Scroll;

    window_event Events[WAYLAND_EVENTS_CAPACITY];
    wayland_mods EventMods[WAYLAND_EVENTS_CAPACITY];
    uint32_t     EventsHead;
    uint32_t     EventsCount;

    uint32_t           Serial;
    uint32_t           DataManager;
    uint32_t           DataDevice;
    uint32_t           PrimaryManager;
    uint32_t           PrimaryDevice;
    uint32_t           Introduced[WAYLAND_SELECTIONS];
    uint32_t           IntroducedMime[WAYLAND_SELECTIONS];
    uint32_t           Offers[WAYLAND_SELECTIONS];
    uint32_t           OfferMime[WAYLAND_SELECTIONS];
    uint32_t           Sources[WAYLAND_SELECTIONS];
    wayland_clipboard* Clipboard;

    uint64_t Modifiers[WAYLAND_MODIFIERS_CAPACITY];
    uint32_t ModifiersCount;
    uint32_t Buffers[WAYLAND_PRESENT_BUFFERS];
    bool     BuffersBusy[WAYLAND_PRESENT_BUFFERS];
    uint32_t LastBuffer;
    uint32_t FrameCallback;
    uint64_t FrameDoneAt;
    uint64_t CommitAt;
    uint32_t PresentClock;
    uint64_t DisplayedFrame;
    uint64_t DisplayedAt;
    uint64_t DisplayedRefreshNs;
};
