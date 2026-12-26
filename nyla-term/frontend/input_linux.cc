static xkb_compose_state* ComposeState;

static void
PlatformInit(frontend* App)
{
    Frame(App, nullptr, false, 0);

    xkb_compose_table* ComposeTable =
        xkb_compose_table_new_from_locale(WinGetXkbContext(), "C.UTF-8", XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (ComposeTable)
        ComposeState = xkb_compose_state_new(ComposeTable, XKB_COMPOSE_STATE_NO_FLAGS);
}

static void
NativeKey(window_event* E)
{
    if (E->Key != Key_Unknown)
        return;

    switch (xkb_state_key_get_one_sym(WinGetXkbState(), E->Keycode)) {
    case XKB_KEY_KP_Enter: {
        E->Key = Key_Enter;
    } break;

    case XKB_KEY_KP_Tab: {
        E->Key = Key_Tab;
    } break;

    case XKB_KEY_KP_Home: {
        E->Key = Key_Home;
    } break;

    case XKB_KEY_KP_End: {
        E->Key = Key_End;
    } break;

    case XKB_KEY_KP_Left: {
        E->Key = Key_ArrowLeft;
    } break;

    case XKB_KEY_KP_Right: {
        E->Key = Key_ArrowRight;
    } break;

    case XKB_KEY_KP_Up: {
        E->Key = Key_ArrowUp;
    } break;

    case XKB_KEY_KP_Down: {
        E->Key = Key_ArrowDown;
    } break;

    case XKB_KEY_KP_Prior: {
        E->Key = Key_PageUp;
    } break;

    case XKB_KEY_KP_Next: {
        E->Key = Key_PageDown;
    } break;

    case XKB_KEY_KP_Insert: {
        E->Key = Key_Insert;
    } break;

    case XKB_KEY_KP_Delete: {
        E->Key = Key_Delete;
    } break;

    default: {
    } break;
    }
}

static void
Text(frontend* App, window_event* E)
{
    xkb_state* State = WinGetXkbState();
    bool Ctrl = E->Modifiers & WindowModifier_Ctrl;
    bool Alt = E->Modifiers & WindowModifier_Alt;
    char Text[128];
    int Count = 0;
    xkb_keysym_t Sym = xkb_state_key_get_one_sym(State, E->Keycode);
    if (Sym == XKB_KEY_KP_Begin) {
        uint32_t Modifier = 1 + ((E->Modifiers & WindowModifier_Shift) != 0) + Ctrl * 4 + Alt * 2;
        Count = Modifier > 1 ? snprintf(Text, sizeof(Text), "\x1b[1;%uE", Modifier) :
                              snprintf(Text, sizeof(Text), "\x1b[E");

        Alt = false;
    } else if (Ctrl) {
        uint32_t Cp = xkb_keysym_to_utf32(Sym);
        if (Cp >= 'a' && Cp <= 'z')
            Cp -= 'a' - 'A';

        if (Cp >= '@' && Cp <= '_') {
            Text[0] = (char)(Cp & 31);
            Count = 1;
        } else if (Cp == ' ' || Cp == '2') {
            Text[0] = 0;
            Count = 1;
        } else if (Cp == '?' || Cp == '8') {
            Text[0] = 127;
            Count = 1;
        } else if (Cp >= '3' && Cp <= '7') {
            Text[0] = (char)(Cp - '3' + 27);
            Count = 1;
        } else if (Cp == '/' || Cp == '-') {
            Text[0] = 31;
            Count = 1;
        }
    } else {
        if (ComposeState) {
            xkb_compose_state_feed(ComposeState, Sym);

            xkb_compose_status Status = xkb_compose_state_get_status(ComposeState);
            if (Status == XKB_COMPOSE_COMPOSING)
                return;

            if (Status == XKB_COMPOSE_COMPOSED) {
                Count = xkb_compose_state_get_utf8(ComposeState, Text, sizeof(Text));
                xkb_compose_state_reset(ComposeState);
            } else if (Status == XKB_COMPOSE_CANCELLED) {
                xkb_compose_state_reset(ComposeState);
                return;
            } else {
                Count = xkb_state_key_get_utf8(State, E->Keycode, Text, sizeof(Text));
            }
        } else {
            Count = xkb_state_key_get_utf8(State, E->Keycode, Text, sizeof(Text));
        }

        if (Count && (uint8_t)Text[0] < 32)
            return;
    }

    if (Count > 0 && Count < (int)sizeof(Text) - 1) {
        if (Alt) {
            memmove(Text + 1, Text, (size_t)Count);
            Text[0] = 27;
            ++Count;
        }

        Send(App, byteview{(uint8_t*)Text, (uint32_t)Count}, true);
    }
}

static void
PollEvents(frontend* App)
{
    for (uint32_t i = 0; i < 1024; ++i) {
        window_event E{};

        if (!WinPollEvent(&E))
            break;

        InvalidateEvent(App, &E);

        bool Down = E.Type == WindowEvent_KeyDown;
        bool Up = E.Type == WindowEvent_KeyUp;

        if (Down || Up) {
            NativeKey(&E);

            bool Shift = (E.Modifiers & WindowModifier_Shift) != 0;
            bool Ctrl = (E.Modifiers & WindowModifier_Ctrl) != 0;
            bool Alt = (E.Modifiers & WindowModifier_Alt) != 0;
            App->Input.Keys[Key_LeftShift] = Shift;
            App->Input.Keys[Key_LeftCtrl] = Ctrl;
            App->Input.Keys[Key_LeftAlt] = Alt;
            App->Input.Keys[Key_RightShift] = App->Input.Keys[Key_RightCtrl] = App->Input.Keys[Key_RightAlt] = false;

            if (Down)
                App->Input.Flags |= INPUT_FEEDBACK_PENDING;

            if (MetaKey(App, E.Key, Down)) {
            } else if (Down && Shift && Ctrl && E.Key == Key_C) {
                OwnClipboard(App);
            } else if (Down && Shift && Ctrl && E.Key == Key_V) {
                Paste(App, WindowClipboard_Clipboard);
            } else {
                Key(App, E.Key, Down);

                if (Down && TextKey(E.Key))
                    Text(App, &E);
            }
        } else if (E.Type == WindowEvent_Focus) {
            if (!E.Focused) {
                memset(App->Input.Keys, 0, sizeof(App->Input.Keys));
                App->Input.Flags &= ~INPUT_MOUSE_MASK;
                CancelPointer(App);
            }

            if (App->Screen.Flags & VIEW_FOCUS_REPORTING)
                Send(App, E.Focused ? "\x1b[I"_s : "\x1b[O"_s, false);
        } else if (E.Type == WindowEvent_Quit) {
            App->Flags |= APP_QUIT;
            break;
        } else if (E.Type == WindowEvent_Resize) {
            if (App->Screen.Flags & VIEW_SELECTING)
                App->Screen.Flags &= ~(VIEW_SELECTED);

            CancelPointer(App);
            App->Input.Flags &= ~INPUT_MOUSE_MASK;
            RhiTriggerSwapchainRecreate();
        } else if (E.Type >= WindowEvent_MouseDown && E.Type <= WindowEvent_MouseWheel) {
            if (E.Type == WindowEvent_MouseMove && !(E.Mouse.Buttons & (1u << MouseButton_Left))) {
                App->Screen.Flags &= ~(VIEW_SCROLLBAR_PRESSED | VIEW_SCROLLBAR_DRAGGING);
                App->Input.Flags &= ~1u;
                FinishSelection(App);
            }

            bool Reported = HandleMouse(App, &E, 3);

            if (!Reported && E.Type == WindowEvent_MouseDown && E.Mouse.Button == MouseButton_Middle)
                Paste(App, WindowClipboard_Primary);
        }
    }

    PollPaste(App);
}
