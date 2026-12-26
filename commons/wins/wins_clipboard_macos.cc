static NSPasteboard* MacClipboard;

static void
WinInitNativeClipboard()
{
    MacClipboard = [NSPasteboard generalPasteboard];
}

static bool
WinWriteClipboard(byteview Bytes, window_clipboard Selection)
{
    (void)Selection;

    NSString* Text = [[NSString alloc] initWithBytes:Bytes.Data length:Bytes.Size encoding:NSUTF8StringEncoding];
    if (!Text)
        return false;

    [MacClipboard clearContents];

    bool Written = [MacClipboard setString:Text forType:NSPasteboardTypeString];
    [Text release];

    return Written;
}

static bool
WinReadNativeClipboard(window_clipboard Selection)
{
    (void)Selection;

    NSData* Data = [[MacClipboard stringForType:NSPasteboardTypeString] dataUsingEncoding:NSUTF8StringEncoding];
    bool Success = Data && [Data length] <= WINDOW_CLIPBOARD_CAPACITY;
    if (Success) {
        WinClipboardData->Size = (uint32_t)[Data length];
        if (WinClipboardData->Size)
            memcpy(WinClipboardData->Bytes, [Data bytes], WinClipboardData->Size);
    }

    WinFinishClipboard(Success);

    return true;
}

static void
WinProgressClipboard()
{
}
