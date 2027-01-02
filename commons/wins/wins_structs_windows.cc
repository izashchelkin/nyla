#define WIN_EVENTS_QUEUE_SIZE 256

#define FLAG_WIN_QUIT 1
#define FLAG_WIN_RESIZE 2
#define FLAG_WIN_REPAINT 4

struct win_state
{
    window_config          Config;
    bool                   Opened;
    window_cursor          Cursor;
    window_clipboard_data* ClipboardData;
    HINSTANCE              Instance;
    HWND                   Window;
    RECT                   WinRect;
    LONG_PTR               WindowedStyle;
    WINDOWPLACEMENT        WindowedPlacement;
    bool                   Fullscreen;
    bool                   Minimized;

    uint32_t Flags;

    window_event EventsQueue[WIN_EVENTS_QUEUE_SIZE];
    MSG          NativeEvents[WIN_EVENTS_QUEUE_SIZE];
    MSG          NativeEvent;
    uint64_t     EventsQueueRead;
    uint64_t     EventsQueueWrite;
};
