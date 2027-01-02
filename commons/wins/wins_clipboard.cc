static void
WinInitClipboard()
{
    if (WinState->ClipboardData)
        return;

    WinState->ClipboardData = PUSH_ALLOC(&PermanentAlloc, window_clipboard_data, 1);
    WinInitNativeClipboard();
}

static bool
WinSetClipboard(byteview Bytes, window_clipboard Selection)
{
    DASSERT(WinState->Opened);
    DASSERT(Selection == WindowClipboard_Clipboard || Selection == WindowClipboard_Primary);

    if (Bytes.Size > WINDOW_CLIPBOARD_CAPACITY)
        return false;

    WinInitClipboard();

    return WinWriteClipboard(Bytes, Selection);
}

static bool
WinRequestClipboard(window_clipboard Selection)
{
    DASSERT(WinState->Opened);
    DASSERT(Selection == WindowClipboard_Clipboard || Selection == WindowClipboard_Primary);

    WinInitClipboard();

    if (WinState->ClipboardData->Result != WindowClipboard_Idle)
        return false;

    WinState->ClipboardData->Size = 0;
    WinState->ClipboardData->Result = WindowClipboard_Pending;

    if (WinReadNativeClipboard(Selection))
        return true;

    WinState->ClipboardData->Result = WindowClipboard_Idle;

    return false;
}

static window_clipboard_result
WinPollClipboard(byteview* Bytes)
{
    *Bytes = byteview{};

    if (!WinState->ClipboardData)
        return WindowClipboard_Idle;

    WinProgressClipboard();

    window_clipboard_result Result = WinState->ClipboardData->Result;
    if (Result == WindowClipboard_Ready)
        *Bytes = byteview{WinState->ClipboardData->Bytes, WinState->ClipboardData->Size};

    if (Result == WindowClipboard_Ready || Result == WindowClipboard_Failed)
        WinState->ClipboardData->Result = WindowClipboard_Idle;

    return Result;
}
