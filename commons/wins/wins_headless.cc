#define HEADLESS_REFRESH_HZ 60

static uint64_t
WinGetFrameIntervalUs()
{
    return 1'000'000ull / HEADLESS_REFRESH_HZ;
}

static void
WinShow()
{
}

static void
WinSetFullscreen(bool Fullscreen)
{
    WinState->Config.Fullscreen = Fullscreen;
}

static void
WinToggleFullscreen()
{
    WinSetFullscreen(!WinState->Config.Fullscreen);
}

static void
WinSetMaxSize(uint32_t Width, uint32_t Height)
{
    WinState->Config.Width = Width;
    WinState->Config.Height = Height;
    WinState->Config.MaxSize = true;
    WinApplyDeviceProfile();
}

static float
WinGetPixelScale()
{
#if defined(NYLA_HEADLESS_RETINA)
    return 2.0f;
#else
    return 1.0f;
#endif
}

static uint32_t
WinGetContentScale()
{
    return (uint32_t)(100 * WinGetPixelScale());
}

static uint32_t
WinGetSubpixelOrder()
{
    return 0;
}

static void
WinGetSize(uint32_t* Width, uint32_t* Height)
{
    WinApplyDeviceProfile();

#if defined(NYLA_HEADLESS_WIDTH)
    *Width = NYLA_HEADLESS_WIDTH;
#else
    *Width = WinState->Config.Width * (uint32_t)WinGetPixelScale();
#endif
#if defined(NYLA_HEADLESS_HEIGHT)
    *Height = NYLA_HEADLESS_HEIGHT;
#else
    *Height = WinState->Config.Height * (uint32_t)WinGetPixelScale();
#endif
}

static void
WinSetTitle(byteview Title)
{
    (void)Title;
}

static void
WinSetCursor(window_cursor Cursor)
{
    WinState->Cursor = Cursor;
}

static void
WinInitClipboard()
{
}

static void
WinProgressClipboard()
{
}

static bool
WinSetClipboard(byteview Bytes, window_clipboard Selection)
{
    DASSERT(Selection == WindowClipboard_Clipboard || Selection == WindowClipboard_Primary);
    (void)Bytes;

    return false;
}

static bool
WinRequestClipboard(window_clipboard Selection)
{
    DASSERT(Selection == WindowClipboard_Clipboard || Selection == WindowClipboard_Primary);

    return false;
}

static window_clipboard_result
WinPollClipboard(byteview* Bytes)
{
    *Bytes = byteview{};

    return WindowClipboard_Idle;
}
