static LRESULT CALLBACK
WindowsInputProc(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
{
    frontend* App = WindowsInput.App;
    if (Message == WM_ENTERSIZEMOVE) {
        App->Renderer.Flags |= RENDERER_LIVE_RESIZE;
        SetTimer(Window, 1, (UINT)MaxU64((uint64_t)1, App->Renderer.FrameInterval / 1000), nullptr);
    }

    if (Message == WM_TIMER && WParam == 1) {
        Read(App);
        uint32_t Width;
        uint32_t Height;
        WinGetSize(&Width, &Height);
        if (Width != App->Renderer.Width || Height != App->Renderer.Height) {
            CancelPointer(App);
            App->Input.Flags &= ~INPUT_MOUSE_MASK;
            App->Renderer.Flags |= RENDERER_RESIZE_PENDING | RENDERER_REDRAW | RENDERER_URGENT;
        }

        uint64_t Now = GetMonoTimeMicros();
        if (FrameDeadline(App, Now) <= Now) {
            App->Renderer.NextFrame = Now + App->Renderer.FrameInterval;
            Frame(App, nullptr, !(App->Renderer.Flags & RENDERER_DIRTY), Now);
        }

        return 0;
    }

    if (Message == WM_EXITSIZEMOVE) {
        KillTimer(Window, 1);
        App->Renderer.Flags &= ~RENDERER_LIVE_RESIZE;
        App->Renderer.Flags |= RENDERER_RESIZE_PENDING | RENDERER_DIRTY | RENDERER_URGENT;
        App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
    }

    return CallWindowProcW(WindowsInput.Previous, Window, Message, WParam, LParam);
}

static void
PlatformInit(frontend* App)
{
    Frame(App, nullptr, false, 0);

    WindowsInput.App = App;
    WindowsInput.Previous = (WNDPROC)SetWindowLongPtrW(Win32->Window, GWLP_WNDPROC, (LONG_PTR)WindowsInputProc);
    DASSERT(WindowsInput.Previous);
}

static void
PollEvents(frontend* App)
{
    for (uint32_t i = 0; i < 1024; ++i) {
        window_event E{};
        if (!WinPollEvent(&E))
            break;

        MSG* Native = (MSG*)E.Native;
        InvalidateEvent(App, &E);
        if (E.Type == WindowEvent_KeyDown || E.Type == WindowEvent_KeyUp) {
            bool Down = E.Type == WindowEvent_KeyDown;
            bool AltGr = (GetKeyState(VK_RMENU) & 0x8000) && (GetKeyState(VK_CONTROL) & 0x8000);
            bool Ctrl = !AltGr && (E.Modifiers & WindowModifier_Ctrl);
            bool Alt = !AltGr && (E.Modifiers & WindowModifier_Alt);
            bool Shift = (E.Modifiers & WindowModifier_Shift) != 0;
            App->Input.Keys[Key_LeftCtrl] = Ctrl;
            App->Input.Keys[Key_LeftAlt] = Alt;
            App->Input.Keys[Key_LeftShift] = Shift;
            App->Input.Keys[Key_RightCtrl] = App->Input.Keys[Key_RightAlt] = App->Input.Keys[Key_RightShift] = false;
            if (Down)
                App->Input.Flags |= INPUT_FEEDBACK_PENDING;

            bool Handled = Down && Alt && E.Key == Key_F4;
            if (Handled)
                PostMessageW(Win32->Window, WM_CLOSE, 0, 0);
            else
                Handled = MetaKey(App, E.Key, Down);

            if (!Handled && Down && Ctrl && Shift && E.Key == Key_C) {
                OwnClipboard(App);
                Handled = true;
            } else if (!Handled && Down && Ctrl && Shift && E.Key == Key_V) {
                if (IsClipboardFormatAvailable(CF_UNICODETEXT)) {
                    Paste(App, WindowClipboard_Clipboard);
                } else {
                    uint8_t Byte = 0x16;
                    Send(App, byteview{&Byte, 1}, true);
                }

                Handled = true;
            }

            if (!Handled)
                Key(App, E.Key, Down);

            if (Down && Native) {
                uint32_t Scan = ((uint32_t)Native->lParam >> 16) & 511;
                WindowsInput.Suppressed[Scan] = Handled || E.Key == Key_Enter || E.Key == Key_Tab ||
                                                E.Key == Key_Backspace || E.Key == Key_Escape;
                WindowsInput.Alt[Scan] = Alt;
            }
        } else if (E.Type == WindowEvent_Native && Native &&
                   (Native->message == WM_CHAR || Native->message == WM_SYSCHAR || Native->message == WM_UNICHAR)) {
            uint32_t Scan = ((uint32_t)Native->lParam >> 16) & 511;
            if (!WindowsInput.Suppressed[Scan] && Native->wParam != UNICODE_NOCHAR) {
                uint32_t Repeats = Native->message == WM_UNICHAR ? 1u : MaxU32(1u, (uint32_t)LOWORD(Native->lParam));
                for (uint32_t Repeat = 0; Repeat < Repeats; ++Repeat)
                    WindowsText(App, (uint32_t)Native->wParam, WindowsInput.Alt[Scan]);
            }
        } else if (E.Type == WindowEvent_Focus) {
            if (!E.Focused) {
                memset(App->Input.Keys, 0, sizeof(App->Input.Keys));
                App->Input.Flags &= ~INPUT_MOUSE_MASK;
                WindowsInput.Surrogate = 0;
                CancelPointer(App);
            }

            if (App->Screen.Flags & VIEW_FOCUS_REPORTING)
                Send(App, E.Focused ? "\x1b[I"_s : "\x1b[O"_s, false);
        } else if (E.Type == WindowEvent_Quit) {
            App->Flags |= APP_QUIT;
            break;
        } else if (E.Type == WindowEvent_Resize) {
            CancelPointer(App);
            App->Input.Flags &= ~INPUT_MOUSE_MASK;
            RhiTriggerSwapchainRecreate();
        } else if (E.Type >= WindowEvent_MouseDown && E.Type <= WindowEvent_MouseWheel) {
            if (E.Type == WindowEvent_MouseDown)
                SetCapture(Win32->Window);

            if (E.Type == WindowEvent_MouseUp)
                ReleaseCapture();

            WindowsMouse(App, &E);
        } else if (E.Type == WindowEvent_Native && Native && Native->message == WM_CAPTURECHANGED) {
            App->Screen.Flags &= ~(VIEW_SCROLLBAR_PRESSED | VIEW_SCROLLBAR_DRAGGING);
            App->Input.Flags &= ~INPUT_MOUSE_MASK;
            FinishSelection(App);
        }
    }
}
