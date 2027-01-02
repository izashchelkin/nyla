static win_state* WinState;

static void
Init1()
{
    DASSERT(!WinState);
    WinState = PUSH_ALLOC(&PermanentAlloc, win_state, 1);
    WinState->Config = window_config{"nyla", 1200, 800, false, false};
}

static void
WinApplyDeviceProfile()
{
    device_display Display = DeviceGetDisplay();
    if (Display.Width) {
        WinState->Config.Width = Display.Width;
        WinState->Config.Height = Display.Height;
        WinState->Config.MaxSize = true;
    }

    DASSERT(WinState->Config.Width && WinState->Config.Width <= UINT16_MAX);
    DASSERT(WinState->Config.Height && WinState->Config.Height <= UINT16_MAX);
}

static void
WinConfigure(window_config* Config)
{
    DASSERT(!WinState->Opened && Config && Config->Title);
    WinState->Config = *Config;
    WinApplyDeviceProfile();
}

static void
WinFinishClipboard(bool Success)
{
    WinState->ClipboardData->Result = Success ? WindowClipboard_Ready : WindowClipboard_Failed;
}
