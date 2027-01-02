static void
WinInitNativeClipboard()
{
}

static bool
WinWriteClipboard(byteview Bytes, window_clipboard Selection)
{
    (void)Selection;

    int Count = Bytes.Size ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char*)Bytes.Data,
                                                (int)Bytes.Size, nullptr, 0) : 0;
    if (Bytes.Size && !Count)
        return false;

    HGLOBAL Memory = GlobalAlloc(GMEM_MOVEABLE, ((size_t)Count + 1) * sizeof(wchar_t));
    if (!Memory)
        return false;

    wchar_t* Text = (wchar_t*)GlobalLock(Memory);
    if (!Text) {
        GlobalFree(Memory);

        return false;
    }

    bool Converted = !Count || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char*)Bytes.Data,
                                                  (int)Bytes.Size, Text, Count) == Count;

    Text[Count] = 0;
    GlobalUnlock(Memory);

    bool Written = false;

    if (Converted && OpenClipboard(WinState->Window)) {
        Written = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, Memory);
        CloseClipboard();
    }

    if (!Written)
        GlobalFree(Memory);

    return Written;
}

static bool
WinReadNativeClipboard(window_clipboard Selection)
{
    (void)Selection;

    if (!OpenClipboard(WinState->Window))
        return false;

    bool Success = false;
    HGLOBAL Memory = GetClipboardData(CF_UNICODETEXT);
    if (Memory) {
        size_t Capacity = GlobalSize(Memory) / sizeof(wchar_t);
        wchar_t* Text = (wchar_t*)GlobalLock(Memory);
        if (Text) {
            size_t Limit = MIN(Capacity, (size_t)WINDOW_CLIPBOARD_CAPACITY + 1);
            size_t Length = 0;

            while (Length < Limit && Text[Length])
                ++Length;

            if (Length < Limit) {
                int Count = Length ? WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Text, (int)Length,
                                                         nullptr, 0, nullptr, nullptr) : 0;
                if ((!Length || Count > 0) && Count <= (int)WINDOW_CLIPBOARD_CAPACITY) {
                    Success = !Length || WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Text, (int)Length,
                                                            (char*)WinState->ClipboardData->Bytes, Count, nullptr, nullptr) == Count;
                    if (Success)
                        WinState->ClipboardData->Size = (uint32_t)Count;
                }
            }

            GlobalUnlock(Memory);
        }
    }

    CloseClipboard();
    WinFinishClipboard(Success);

    return true;
}

static void
WinProgressClipboard()
{
}
