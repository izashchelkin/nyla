enum key : int
{
    Key_Unknown,

    Key_Escape,
    Key_Grave,
    Key_1,
    Key_2,
    Key_3,
    Key_4,
    Key_5,
    Key_6,
    Key_7,
    Key_8,
    Key_9,
    Key_0,
    Key_Minus,
    Key_Equal,
    Key_Backspace,

    Key_Tab,
    Key_Q,
    Key_W,
    Key_E,
    Key_R,
    Key_T,
    Key_Y,
    Key_U,
    Key_I,
    Key_O,
    Key_P,
    Key_LeftBracket,
    Key_RightBracket,
    Key_Enter,

    Key_CapsLock,
    Key_A,
    Key_S,
    Key_D,
    Key_F,
    Key_G,
    Key_H,
    Key_J,
    Key_K,
    Key_L,
    Key_Semicolon,
    Key_Apostrophe,

    Key_LeftShift,
    Key_Z,
    Key_X,
    Key_C,

    Key_V,
    Key_B,
    Key_N,
    Key_M,
    Key_Comma,
    Key_Period,
    Key_Slash,
    Key_RightShift,

    Key_LeftCtrl,
    Key_LeftAlt,
    Key_Space,
    Key_RightAlt,
    Key_RightCtrl,

    Key_ArrowLeft,
    Key_ArrowRight,
    Key_ArrowUp,
    Key_ArrowDown,

    Key_Home,
    Key_End,
    Key_PageUp,
    Key_PageDown,
    Key_Insert,
    Key_Delete,

    Key_F1,
    Key_F2,
    Key_F3,
    Key_F4,
    Key_F5,
    Key_F6,
    Key_F7,
    Key_F8,
    Key_F9,
    Key_F10,
    Key_F11,
    Key_F12,

    Key_Count,
};

struct window
{
    uintptr_t Handle;
};

struct window_size
{
    uint32_t Width;
    uint32_t Height;
};

struct window_config
{
    const char* Title;
    uint32_t    Width;
    uint32_t    Height;
    bool        Fullscreen;
    bool        MaxSize;
};

static window_config WinConfig{"nyla", 1200, 800, false, false};
static bool WinOpened;

static void
WinApplyDeviceProfile()
{
    device_display Display = DeviceGetDisplay();
    if (Display.Width) {
        WinConfig.Width = Display.Width;
        WinConfig.Height = Display.Height;
        WinConfig.MaxSize = true;
    }

    DASSERT(WinConfig.Width && WinConfig.Width <= UINT16_MAX);
    DASSERT(WinConfig.Height && WinConfig.Height <= UINT16_MAX);
}

static void
WinConfigure(window_config* Config)
{
    DASSERT(!WinOpened && Config && Config->Title);
    WinConfig = *Config;
    WinApplyDeviceProfile();
}

enum mouse_button : int
{
    MouseButton_None = 0,
    MouseButton_Left,
    MouseButton_Right,
    MouseButton_Middle,

    MouseButton_Count,
};

enum window_event_type
{
    WindowEvent_KeyDown,
    WindowEvent_KeyUp,

    WindowEvent_MouseDown,
    WindowEvent_MouseUp,
    WindowEvent_MouseMove,
    WindowEvent_MouseWheel,

    WindowEvent_Resize,

    WindowEvent_Repaint,
    WindowEvent_Quit,
    WindowEvent_Focus,
    WindowEvent_Visibility,
    WindowEvent_Native
};

enum window_modifier : uint32_t
{
    WindowModifier_Shift = 1 << 0,
    WindowModifier_Ctrl = 1 << 1,
    WindowModifier_Alt = 1 << 2,
    WindowModifier_Super = 1 << 3,
    WindowModifier_CapsLock = 1 << 4,
};

struct window_event
{
    window_event_type Type;
    uint32_t          Modifiers;
    uint32_t          Keycode;
    bool              Repeat;
    void*             Native;

    union
    {
        key  Key;
        bool Focused;
        bool Visible;

        struct
        {
            mouse_button Button;
            int32_t      x;
            int32_t      y;
            int32_t      Wheel;
            uint32_t     Buttons;
        } Mouse;
    };
};

struct window_wait_source
{
    intptr_t Handle;
    bool     Read;
    bool     Write;
};

enum window_clipboard
{
    WindowClipboard_Clipboard,
    WindowClipboard_Primary,
};

enum window_clipboard_result
{
    WindowClipboard_Idle,
    WindowClipboard_Pending,
    WindowClipboard_Ready,
    WindowClipboard_Failed,
};

#define WINDOW_CLIPBOARD_CAPACITY (1u << 20)

struct window_clipboard_data
{
    uint8_t                 Bytes[WINDOW_CLIPBOARD_CAPACITY];
    uint32_t                Size;
    window_clipboard_result Result;
};

static window_clipboard_data* WinClipboardData;

static void
WinFinishClipboard(bool Success)
{
    WinClipboardData->Result = Success ? WindowClipboard_Ready : WindowClipboard_Failed;
}

#define KEY_COUNT ((uint32_t)Key_Count)

static uint32_t
WinWaitTimeoutMs(uint64_t Now, uint64_t Deadline)
{
    if (Deadline == UINT64_MAX)
        return UINT32_MAX;

    if (Deadline <= Now)
        return 0;

    uint64_t Delta = Deadline - Now;

    return (uint32_t)MIN(Delta / 1000 + (Delta % 1000 != 0), (uint64_t)INT32_MAX);
}
