static void
WinInitNativeClipboard()
{
    WinState->Pasteboard = [NSPasteboard generalPasteboard];
}

static bool
WinWriteClipboard(byteview Bytes, window_clipboard Selection)
{
    (void)Selection;

    NSString* Text = [[NSString alloc] initWithBytes:Bytes.Data length:Bytes.Size encoding:NSUTF8StringEncoding];
    if (!Text)
        return false;

    [WinState->Pasteboard clearContents];

    bool Written = [WinState->Pasteboard setString:Text forType:NSPasteboardTypeString];
    [Text release];

    return Written;
}

static bool
WinReadNativeClipboard(window_clipboard Selection)
{
    (void)Selection;

    NSData* Data = [[WinState->Pasteboard stringForType:NSPasteboardTypeString] dataUsingEncoding:NSUTF8StringEncoding];
    bool Success = Data && [Data length] <= WINDOW_CLIPBOARD_CAPACITY;
    if (Success) {
        WinState->ClipboardData->Size = (uint32_t)[Data length];
        if (WinState->ClipboardData->Size)
            memcpy(WinState->ClipboardData->Bytes, [Data bytes], WinState->ClipboardData->Size);
    }

    WinFinishClipboard(Success);

    return true;
}

static void
WinProgressClipboard()
{
}
