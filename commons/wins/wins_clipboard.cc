static void
WinInitClipboard()
{
    if (WinClipboardData)
        return;

    WinClipboardData = PUSH_ALLOC(&PermanentAlloc, window_clipboard_data, 1);
    WinInitNativeClipboard();
}

static bool
WinSetClipboard(byteview Bytes, window_clipboard Selection)
{
    DASSERT(WinOpened);
    DASSERT(Selection == WindowClipboard_Clipboard || Selection == WindowClipboard_Primary);

    if (Bytes.Size > WINDOW_CLIPBOARD_CAPACITY)
        return false;

    WinInitClipboard();

    return WinWriteClipboard(Bytes, Selection);
}

static bool
WinRequestClipboard(window_clipboard Selection)
{
    DASSERT(WinOpened);
    DASSERT(Selection == WindowClipboard_Clipboard || Selection == WindowClipboard_Primary);

    WinInitClipboard();

    if (WinClipboardData->Result != WindowClipboard_Idle)
        return false;

    WinClipboardData->Size = 0;
    WinClipboardData->Result = WindowClipboard_Pending;

    if (WinReadNativeClipboard(Selection))
        return true;

    WinClipboardData->Result = WindowClipboard_Idle;

    return false;
}

static window_clipboard_result
WinPollClipboard(byteview* Bytes)
{
    *Bytes = byteview{};

    if (!WinClipboardData)
        return WindowClipboard_Idle;

    WinProgressClipboard();

    window_clipboard_result Result = WinClipboardData->Result;
    if (Result == WindowClipboard_Ready)
        *Bytes = byteview{WinClipboardData->Bytes, WinClipboardData->Size};

    if (Result == WindowClipboard_Ready || Result == WindowClipboard_Failed)
        WinClipboardData->Result = WindowClipboard_Idle;

    return Result;
}
