static float
WinGetPixelScale()
{
    return 1.0f;
}

static HWND
WinGetNativeWindow()
{
    return WinState->Window;
}

#define WIN_TITLE_CAPACITY 1024

static void
WinSetTitle(byteview Title)
{
    DASSERT(WinState->Opened && Title.Size <= WIN_TITLE_CAPACITY);

    wchar_t Text[WIN_TITLE_CAPACITY + 1];
    int Count = 0;

    if (Title.Size) {
        Count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char*)Title.Data, (int)Title.Size, Text,
                                    WIN_TITLE_CAPACITY);
    }

    if (Title.Size && Count <= 0)
        return;

    Text[Count] = 0;
    SetWindowTextW(WinState->Window, Text);
}

static void
WinApplyCursor()
{
    SetCursor(LoadCursorW(nullptr, (LPCWSTR)(WinState->Cursor == WindowCursor_ResizeColumn ? IDC_SIZEWE : IDC_ARROW)));
}

static void
WinSetCursor(window_cursor Cursor)
{
    if (WinState->Cursor == Cursor)
        return;

    WinState->Cursor = Cursor;

    POINT Point;
    if (GetCursorPos(&Point) && WindowFromPoint(Point) == WinState->Window)
        WinApplyCursor();
}

static uint32_t
WinReadModifiers()
{
    return ((GetKeyState(VK_SHIFT) & 0x8000) ? WindowModifier_Shift : 0u) |
           ((GetKeyState(VK_CONTROL) & 0x8000) ? WindowModifier_Ctrl : 0u) |
           ((GetKeyState(VK_MENU) & 0x8000) ? WindowModifier_Alt : 0u) |
           (((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) ? WindowModifier_Super : 0u) |
           ((GetKeyState(VK_CAPITAL) & 1) ? WindowModifier_CapsLock : 0u);
}

static void
WinUpdateFullscreenBounds()
{
    if (!WinState->Fullscreen)
        return;

    MONITORINFO Monitor{};
    Monitor.cbSize = sizeof(Monitor);

    BOOL Found = GetMonitorInfoW(MonitorFromWindow(WinState->Window, MONITOR_DEFAULTTONEAREST), &Monitor);
    DASSERT(Found);

    RECT Bounds = Monitor.rcMonitor;
    BOOL Moved = SetWindowPos(WinState->Window, nullptr, Bounds.left, Bounds.top, Bounds.right - Bounds.left,
                              Bounds.bottom - Bounds.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    DASSERT(Moved);
}

static void
WinSetFullscreen(bool Fullscreen)
{
    DASSERT(WinState->Opened);

    if (WinState->Fullscreen == Fullscreen)
        return;

    bool Visible = IsWindowVisible(WinState->Window) != FALSE;
    WinState->Fullscreen = Fullscreen;

    if (Fullscreen) {
        WinState->WindowedStyle = GetWindowLongPtrW(WinState->Window, GWL_STYLE);
        WinState->WindowedPlacement.length = sizeof(WinState->WindowedPlacement);

        BOOL Saved = GetWindowPlacement(WinState->Window, &WinState->WindowedPlacement);
        DASSERT(Saved);

        SetWindowLongPtrW(WinState->Window, GWL_STYLE, (WinState->WindowedStyle & ~(WS_CAPTION | WS_THICKFRAME)) | WS_POPUP);
        WinUpdateFullscreenBounds();
    } else {
        LONG_PTR Style = WinState->WindowedStyle & ~WS_VISIBLE;

        if (Visible)
            Style |= WS_VISIBLE;

        SetWindowLongPtrW(WinState->Window, GWL_STYLE, Style);

        WINDOWPLACEMENT Placement = WinState->WindowedPlacement;

        if (!Visible)
            Placement.showCmd = SW_HIDE;
        else if (Placement.showCmd == SW_HIDE)
            Placement.showCmd = SW_SHOWNORMAL;

        BOOL Restored = SetWindowPlacement(WinState->Window, &Placement);
        DASSERT(Restored);

        BOOL Changed = SetWindowPos(WinState->Window, nullptr, 0, 0, 0, 0,
                                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

        DASSERT(Changed);
    }

    GetClientRect(WinState->Window, &WinState->WinRect);
    WinState->Flags |= FLAG_WIN_RESIZE;
}

static void
WinToggleFullscreen()
{
    WinSetFullscreen(!WinState->Fullscreen);
}

static void
WinSetMaxSize(uint32_t Width, uint32_t Height)
{
    DASSERT(WinState->Opened);

    WinState->Config.Width = Width;
    WinState->Config.Height = Height;
    WinState->Config.MaxSize = true;
    WinApplyDeviceProfile();

    if (WinState->Fullscreen)
        return;

    RECT Bounds{0, 0, (LONG)WinState->Config.Width, (LONG)WinState->Config.Height};
    AdjustWindowRect(&Bounds, WS_OVERLAPPEDWINDOW, FALSE);
    SetWindowPos(WinState->Window, nullptr, 0, 0, Bounds.right - Bounds.left, Bounds.bottom - Bounds.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static window_event*
WriteEvent(const MSG* Native)
{
    window_event* Ret = &WinState->EventsQueue[WinState->EventsQueueWrite];
    *Ret = window_event{};
    Ret->Modifiers = WinReadModifiers();
    WinState->NativeEvents[WinState->EventsQueueWrite] = *Native;
    WinState->EventsQueueWrite = (WinState->EventsQueueWrite + 1) % WIN_EVENTS_QUEUE_SIZE;

    return Ret;
}

static key
ScanCodeToKey(uint8_t ScanCode, bool Extended)
{
    if (Extended) {
        switch (ScanCode) {
        case 0x38: {
            return Key_RightAlt;
        } break;

        case 0x1D: {
            return Key_RightCtrl;
        } break;

        case 0x4B: {
            return Key_ArrowLeft;
        } break;

        case 0x4D: {
            return Key_ArrowRight;
        } break;

        case 0x48: {
            return Key_ArrowUp;
        } break;

        case 0x50: {
            return Key_ArrowDown;
        } break;

        case 0x47: {
            return Key_Home;
        } break;

        case 0x4F: {
            return Key_End;
        } break;

        case 0x49: {
            return Key_PageUp;
        } break;

        case 0x51: {
            return Key_PageDown;
        } break;

        case 0x52: {
            return Key_Insert;
        } break;

        case 0x53: {
            return Key_Delete;
        } break;

        default: {
            return Key_Unknown;
        } break;
        }
    }

    switch (ScanCode) {
    case 0x01: {
        return Key_Escape;
    } break;

    case 0x29: {
        return Key_Grave;
    } break;

    case 0x02: {
        return Key_1;
    } break;

    case 0x03: {
        return Key_2;
    } break;

    case 0x04: {
        return Key_3;
    } break;

    case 0x05: {
        return Key_4;
    } break;

    case 0x06: {
        return Key_5;
    } break;

    case 0x07: {
        return Key_6;
    } break;

    case 0x08: {
        return Key_7;
    } break;

    case 0x09: {
        return Key_8;
    } break;

    case 0x0A: {
        return Key_9;
    } break;

    case 0x0B: {
        return Key_0;
    } break;

    case 0x0C: {
        return Key_Minus;
    } break;

    case 0x0D: {
        return Key_Equal;
    } break;

    case 0x0E: {
        return Key_Backspace;
    } break;

    case 0x0F: {
        return Key_Tab;
    } break;

    case 0x10: {
        return Key_Q;
    } break;

    case 0x11: {
        return Key_W;
    } break;

    case 0x12: {
        return Key_E;
    } break;

    case 0x13: {
        return Key_R;
    } break;

    case 0x14: {
        return Key_T;
    } break;

    case 0x15: {
        return Key_Y;
    } break;

    case 0x16: {
        return Key_U;
    } break;

    case 0x17: {
        return Key_I;
    } break;

    case 0x18: {
        return Key_O;
    } break;

    case 0x19: {
        return Key_P;
    } break;

    case 0x1A: {
        return Key_LeftBracket;
    } break;

    case 0x1B: {
        return Key_RightBracket;
    } break;

    case 0x1C: {
        return Key_Enter;
    } break;

    case 0x3A: {
        return Key_CapsLock;
    } break;

    case 0x1E: {
        return Key_A;
    } break;

    case 0x1F: {
        return Key_S;
    } break;

    case 0x20: {
        return Key_D;
    } break;

    case 0x21: {
        return Key_F;
    } break;

    case 0x22: {
        return Key_G;
    } break;

    case 0x23: {
        return Key_H;
    } break;

    case 0x24: {
        return Key_J;
    } break;

    case 0x25: {
        return Key_K;
    } break;

    case 0x26: {
        return Key_L;
    } break;

    case 0x27: {
        return Key_Semicolon;
    } break;

    case 0x28: {
        return Key_Apostrophe;
    } break;

    case 0x2A: {
        return Key_LeftShift;
    } break;

    case 0x2C: {
        return Key_Z;
    } break;

    case 0x2D: {
        return Key_X;
    } break;

    case 0x2E: {
        return Key_C;
    } break;

    case 0x2F: {
        return Key_V;
    } break;

    case 0x30: {
        return Key_B;
    } break;

    case 0x31: {
        return Key_N;
    } break;

    case 0x32: {
        return Key_M;
    } break;

    case 0x33: {
        return Key_Comma;
    } break;

    case 0x34: {
        return Key_Period;
    } break;

    case 0x35: {
        return Key_Slash;
    } break;

    case 0x36: {
        return Key_RightShift;
    } break;

    case 0x1D: {
        return Key_LeftCtrl;
    } break;

    case 0x38: {
        return Key_LeftAlt;
    } break;

    case 0x39: {
        return Key_Space;
    } break;

    case 0x3B: {
        return Key_F1;
    } break;

    case 0x3C: {
        return Key_F2;
    } break;

    case 0x3D: {
        return Key_F3;
    } break;

    case 0x3E: {
        return Key_F4;
    } break;

    case 0x3F: {
        return Key_F5;
    } break;

    case 0x40: {
        return Key_F6;
    } break;

    case 0x41: {
        return Key_F7;
    } break;

    case 0x42: {
        return Key_F8;
    } break;

    case 0x43: {
        return Key_F9;
    } break;

    case 0x44: {
        return Key_F10;
    } break;

    case 0x57: {
        return Key_F11;
    } break;

    case 0x58: {
        return Key_F12;
    } break;
    }

    return Key_Unknown;
}

LRESULT
MainWndProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
{
    MSG Native{};
    Native.hwnd = Window;
    Native.message = Message;
    Native.wParam = WParam;
    Native.lParam = LParam;
    Native.time = (DWORD)GetMessageTime();

    DWORD Position = GetMessagePos();
    Native.pt = POINT{(short)LOWORD(Position), (short)HIWORD(Position)};

    switch (Message) {
    case WM_GETMINMAXINFO: {
        if (!WinState->Config.MaxSize)
            return DefWindowProcW(Window, Message, WParam, LParam);

        RECT Bounds{0, 0, (LONG)WinState->Config.Width, (LONG)WinState->Config.Height};
        AdjustWindowRect(&Bounds, WS_OVERLAPPEDWINDOW, FALSE);
        ((MINMAXINFO*)LParam)->ptMaxTrackSize = POINT{Bounds.right - Bounds.left, Bounds.bottom - Bounds.top};
        return 0;
    } break;

    case WM_SETFOCUS:
    case WM_KILLFOCUS: {
        window_event* Event = WriteEvent(&Native);
        Event->Type = WindowEvent_Focus;
        Event->Focused = Message == WM_SETFOCUS;

        return 0;
    } break;

    case WM_PAINT: {
        PAINTSTRUCT Paint{};
        BeginPaint(Window, &Paint);
        EndPaint(Window, &Paint);
        WinState->Flags |= FLAG_WIN_REPAINT;

        return 0;
    } break;

    case WM_CLOSE: {
        WinState->Flags |= FLAG_WIN_QUIT;

        return 0;
    } break;

    case WM_DESTROY: {
        WinState->Flags |= FLAG_WIN_QUIT;
        PostQuitMessage(0);

        return 0;
    } break;

    case WM_SIZE: {
        bool Minimized = WParam == SIZE_MINIMIZED;
        if (Minimized != WinState->Minimized) {
            WinState->Minimized = Minimized;

            window_event* Event = WriteEvent(&Native);
            Event->Type = WindowEvent_Visibility;
            Event->Visible = !Minimized;
        }

        if (!Minimized) {
            WinState->Flags |= FLAG_WIN_RESIZE;
            GetClientRect(WinState->Window, &WinState->WinRect);
        }

        return 0;
    } break;

    case WM_CHAR:
    case WM_SYSCHAR: {
        return 0;
    } break;

    case WM_UNICHAR: {
        return WParam == UNICODE_NOCHAR;
    } break;

    case WM_SYSKEYDOWN:
    case WM_KEYDOWN: {
        UINT ScanCode = (UINT)((LParam >> 16) & 0xFF);
        bool Extended = ((LParam >> 24) & 0x01) != 0;
        bool WasDown = ((LParam >> 30) & 0x01) != 0;

        window_event* Event = WriteEvent(&Native);
        Event->Type = WindowEvent_KeyDown;
        Event->Key = ScanCodeToKey(ScanCode, Extended);
        Event->Repeat = WasDown;

        return 0;
    } break;

    case WM_SYSKEYUP:
    case WM_KEYUP: {
        UINT ScanCode = (UINT)((LParam >> 16) & 0xFF);
        bool Extended = ((LParam >> 24) & 0x01) != 0;

        window_event* Event = WriteEvent(&Native);
        Event->Type = WindowEvent_KeyUp;
        Event->Key = ScanCodeToKey(ScanCode, Extended);

        return 0;
    } break;

    case WM_SETCURSOR: {
        if (LOWORD(LParam) != HTCLIENT)
            return DefWindowProcW(Window, Message, WParam, LParam);

        WinApplyCursor();

        return TRUE;
    } break;

    case WM_MOUSEMOVE: {
        window_event* Event = WriteEvent(&Native);
        Event->Type = WindowEvent_MouseMove;
        Event->Mouse.Button = MouseButton_None;
        Event->Mouse.x = (short)LOWORD(LParam);
        Event->Mouse.y = (short)HIWORD(LParam);

        return 0;
    } break;

    case WM_LBUTTONDOWN: {
        window_event* Event = WriteEvent(&Native);
        Event->Type = WindowEvent_MouseDown;
        Event->Mouse.Button = MouseButton_Left;
        Event->Mouse.x = (short)LOWORD(LParam);
        Event->Mouse.y = (short)HIWORD(LParam);

        return 0;
    } break;

    case WM_LBUTTONUP: {
        window_event* Event = WriteEvent(&Native);
        Event->Type = WindowEvent_MouseUp;
        Event->Mouse.Button = MouseButton_Left;
        Event->Mouse.x = (short)LOWORD(LParam);
        Event->Mouse.y = (short)HIWORD(LParam);

        return 0;
    } break;

    case WM_RBUTTONDOWN: {
        window_event* Event = WriteEvent(&Native);
        Event->Type = WindowEvent_MouseDown;
        Event->Mouse.Button = MouseButton_Right;
        Event->Mouse.x = (short)LOWORD(LParam);
        Event->Mouse.y = (short)HIWORD(LParam);

        return 0;
    } break;

    case WM_RBUTTONUP: {
        window_event* Event = WriteEvent(&Native);
        Event->Type = WindowEvent_MouseUp;
        Event->Mouse.Button = MouseButton_Right;
        Event->Mouse.x = (short)LOWORD(LParam);
        Event->Mouse.y = (short)HIWORD(LParam);

        return 0;
    } break;

    case WM_MBUTTONDOWN: {
        window_event* Event = WriteEvent(&Native);
        Event->Type = WindowEvent_MouseDown;
        Event->Mouse.Button = MouseButton_Middle;
        Event->Mouse.x = (short)LOWORD(LParam);
        Event->Mouse.y = (short)HIWORD(LParam);

        return 0;
    } break;

    case WM_MBUTTONUP: {
        window_event* Event = WriteEvent(&Native);
        Event->Type = WindowEvent_MouseUp;
        Event->Mouse.Button = MouseButton_Middle;
        Event->Mouse.x = (short)LOWORD(LParam);
        Event->Mouse.y = (short)HIWORD(LParam);

        return 0;
    } break;

    case WM_MOUSEWHEEL: {
        POINT Point{(short)LOWORD(LParam), (short)HIWORD(LParam)};
        ScreenToClient(Window, &Point);

        window_event* Event = WriteEvent(&Native);
        Event->Type = WindowEvent_MouseWheel;
        Event->Mouse.Button = MouseButton_None;
        Event->Mouse.Wheel = GET_WHEEL_DELTA_WPARAM(WParam) / WHEEL_DELTA;
        Event->Mouse.x = Point.x;
        Event->Mouse.y = Point.y;

        return 0;
    } break;

    case WM_DISPLAYCHANGE: {
        WinUpdateFullscreenBounds();

        return DefWindowProcW(Window, Message, WParam, LParam);
    } break;

    default: {
        return DefWindowProcW(Window, Message, WParam, LParam);
    } break;
    }
}

static void
WinOpen()
{
    DASSERT(!WinState->Opened);
    WinApplyDeviceProfile();

    wchar_t Name[] = L"nyla";
    int TitleSize = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, WinState->Config.Title, -1, nullptr, 0);
    DASSERT(TitleSize > 0, "invalid window title");

    wchar_t* Title = PUSH_ALLOC(&PermanentAlloc, wchar_t, TitleSize);
    int Written = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, WinState->Config.Title, -1, Title, TitleSize);
    DASSERT(Written == TitleSize);

    DWORD Style = WS_OVERLAPPEDWINDOW;
    RECT Bounds{0, 0, (LONG)WinState->Config.Width, (LONG)WinState->Config.Height};
    BOOL Adjusted = AdjustWindowRect(&Bounds, Style, FALSE);
    DASSERT(Adjusted);

    WNDCLASSW WindowClass{
        .lpfnWndProc = MainWndProc,
        .hInstance = WinState->Instance,
        .hIcon = LoadIconW(WinState->Instance, MAKEINTRESOURCEW(1)),
        .hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW),
        .lpszClassName = Name,
    };

    RegisterClassW(&WindowClass);

    WinState->Window = CreateWindowExW(0, Name, Title, Style, CW_USEDEFAULT, CW_USEDEFAULT, Bounds.right - Bounds.left,
                              Bounds.bottom - Bounds.top, nullptr, nullptr, WinState->Instance, nullptr);

    DASSERT(WinState->Window, "could not create window");

    WinState->Opened = true;
    WinSetFullscreen(WinState->Config.Fullscreen);
    GetClientRect(WinState->Window, &WinState->WinRect);
}

static void
WinShow()
{
    ShowWindow(WinState->Window, SW_SHOW);
    UpdateWindow(WinState->Window);

    GetClientRect(WinState->Window, &WinState->WinRect);
}

static void
WinGetSize(uint32_t* Width, uint32_t* Height)
{
    *Width = WinState->WinRect.right - WinState->WinRect.left;
    *Height = WinState->WinRect.bottom - WinState->WinRect.top;
}

static uint64_t
WinGetFrameIntervalUs()
{
    return 1'000'000ull / 144ull;
}

static uint32_t
WinGetContentScale()
{
    return 100;
}

static uint32_t
WinGetSubpixelOrder()
{
    UINT Type = 0;
    UINT Orientation = 0;
    if (!SystemParametersInfoW(SPI_GETFONTSMOOTHINGTYPE, 0, &Type, 0) || Type != FE_FONTSMOOTHINGCLEARTYPE)
        return 0;

    if (!SystemParametersInfoW(SPI_GETFONTSMOOTHINGORIENTATION, 0, &Orientation, 0))
        return 0;

    return Orientation == FE_FONTSMOOTHINGORIENTATIONBGR ? 2 : 1;
}

static bool
WinPollEvent(window_event* OutEvent)
{
    memset(OutEvent, 0, sizeof(*OutEvent));

    for (;;) {
        if (WinState->EventsQueueWrite != WinState->EventsQueueRead)
            break;

        if (WinState->Flags)
            break;

        MSG Msg{};

        if (!PeekMessageW(&Msg, nullptr, 0, 0, PM_REMOVE))
            break;

        if (Msg.message == WM_QUIT) {
            WinState->Flags |= FLAG_WIN_QUIT;
            break;
        }

        TranslateMessage(&Msg);
        DispatchMessageW(&Msg);

        if (WinState->EventsQueueWrite == WinState->EventsQueueRead && !WinState->Flags) {
            WinState->NativeEvent = Msg;
            OutEvent->Type = WindowEvent_Native;
            OutEvent->Native = &WinState->NativeEvent;

            return true;
        }
    }

    if (WinState->Flags & FLAG_WIN_QUIT) {
        OutEvent->Type = WindowEvent_Quit;
        WinState->Flags &= ~FLAG_WIN_QUIT;

        return true;
    }

    if (WinState->Flags & FLAG_WIN_RESIZE) {
        OutEvent->Type = WindowEvent_Resize;
        WinState->Flags &= ~FLAG_WIN_RESIZE;

        return true;
    }

    if (WinState->Flags & FLAG_WIN_REPAINT) {
        OutEvent->Type = WindowEvent_Repaint;
        WinState->Flags &= ~FLAG_WIN_REPAINT;

        return true;
    }

    if (WinState->EventsQueueWrite != WinState->EventsQueueRead) {
        *OutEvent = WinState->EventsQueue[WinState->EventsQueueRead];
        WinState->NativeEvent = WinState->NativeEvents[WinState->EventsQueueRead];
        OutEvent->Native = &WinState->NativeEvent;
        WinState->EventsQueueRead = (WinState->EventsQueueRead + 1) % WIN_EVENTS_QUEUE_SIZE;

        return true;
    }

    return false;
}

static void
Init2()
{
    WinState->Instance = GetModuleHandleW(nullptr);

#ifndef NDEBUG
    AllocConsole();

    HANDLE HConOut =
        CreateFileA("CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);

    HANDLE HConIn =
        CreateFileA("CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);

    SetStdHandle(STD_INPUT_HANDLE, HConIn);
    SetStdHandle(STD_OUTPUT_HANDLE, HConOut);
    SetStdHandle(STD_ERROR_HANDLE, HConOut);

    FILE* Dummy;
    freopen_s(&Dummy, "CONOUT$", "w", stdout);
    freopen_s(&Dummy, "CONIN$", "r", stdin);
    freopen_s(&Dummy, "CONOUT$", "w", stderr);
#endif
}


static void
WinWaitSource(uint64_t Now, uint64_t Deadline, window_wait_source* Source)
{
    HANDLE Handle = Source ? (HANDLE)Source->Handle : nullptr;
    MsgWaitForMultipleObjectsEx(Source ? 1 : 0, Source ? &Handle : nullptr, WinWaitTimeoutMs(Now, Deadline),
                                QS_ALLINPUT, MWMO_INPUTAVAILABLE);
}
