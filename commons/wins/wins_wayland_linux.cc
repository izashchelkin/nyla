static float
WinGetPixelScale()
{
    return 1.0f;
}

static const char* WlTextMimes[] = {"text/plain;charset=utf-8", "UTF8_STRING", "text/plain"};

static void
WlApplyMods(wayland_mods* Mods)
{
    if (WinState->XkbState)
        xkb_state_update_mask(WinState->XkbState, Mods->Depressed, Mods->Latched, Mods->Locked, 0, 0, Mods->Group);
}

static bool
WlModActive(const char* Name)
{
    return xkb_state_mod_name_is_active(WinState->XkbState, Name, XKB_STATE_MODS_EFFECTIVE) > 0;
}

static uint32_t
WlModifiers()
{
    if (!WinState->XkbState)
        return 0;

    WlApplyMods(&WinState->Mods);

    return (WlModActive(XKB_MOD_NAME_SHIFT) ? WindowModifier_Shift : 0u) |
           (WlModActive(XKB_MOD_NAME_CTRL) ? WindowModifier_Ctrl : 0u) |
           (WlModActive(XKB_MOD_NAME_ALT) ? WindowModifier_Alt : 0u) |
           (WlModActive(XKB_MOD_NAME_LOGO) ? WindowModifier_Super : 0u) |
           (WlModActive(XKB_MOD_NAME_CAPS) ? WindowModifier_CapsLock : 0u);
}

static window_event*
WlPushEvent(window_event_type Type)
{
    if (WinState->EventsCount == WAYLAND_EVENTS_CAPACITY) {
        WinState->EventsHead = (WinState->EventsHead + 1) % WAYLAND_EVENTS_CAPACITY;
        --WinState->EventsCount;
    }

    uint32_t Index = (WinState->EventsHead + WinState->EventsCount++) % WAYLAND_EVENTS_CAPACITY;
    window_event* E = &WinState->Events[Index];
    *E = window_event{};
    E->Type = Type;
    E->Modifiers = WlModifiers();
    WinState->EventMods[Index] = WinState->Mods;

    return E;
}

static window_event*
WlPushMouse(window_event_type Type)
{
    window_event* E = WlPushEvent(Type);
    E->Mouse.x = WinState->PointerX * (int32_t)MAX(WinState->BufferScale, 1u);
    E->Mouse.y = WinState->PointerY * (int32_t)MAX(WinState->BufferScale, 1u);
    E->Mouse.Buttons = WinState->Buttons;

    return E;
}

static void
WlFail()
{
    if (WinState->Failed)
        return;

    WinState->Failed = true;
    WlPushEvent(WindowEvent_Quit);
}

static void
WlFlush()
{
    if (!WaylandFlush(&WinState->Conn))
        WlFail();
}

static wayland_output*
WlFindOutput(uint32_t Id)
{
    for (uint32_t i = 0; i < WinState->OutputsCount; ++i) {
        if (WinState->Outputs[i].Id == Id)
            return &WinState->Outputs[i];
    }

    return nullptr;
}

static wayland_output*
WlCurrentOutput()
{
    wayland_output* Output = WinState->Entered ? WlFindOutput(WinState->Entered) : nullptr;
    if (!Output && WinState->OutputsCount)
        Output = &WinState->Outputs[0];

    return Output;
}

static void
WlUpdateBufferScale()
{
    wayland_output* Output = WlCurrentOutput();
    uint32_t Scale = Output ? (uint32_t)MAX(Output->Scale, 1) : 1;
    if (!WinState->Surface || Scale == WinState->BufferScale)
        return;

    WinState->BufferScale = Scale;
    wayland_buffer* Cmd = &WinState->WaylandCmd;
    WAYLAND_PUSH(Cmd, WinState->Surface, SURFACE_SET_BUFFER_SCALE, WIRE_INT(Scale));
    WaylandSubmit(&WinState->Conn, Cmd);
    if (WinState->Configured) {
        WinState->Width = WinState->LogicalWidth * Scale;
        WinState->Height = WinState->LogicalHeight * Scale;
        WlPushEvent(WindowEvent_Resize);
    }
}

static void
WlRefreshKeyCodes()
{
    for (uint32_t i = 1; i < KEY_COUNT; ++i) {
        xkb_keycode_t Keycode = xkb_keymap_key_by_name(WinState->XkbKeymap, XkbKeyName((key)i));
        WinState->KeyCodes[i] = Keycode == XKB_KEYCODE_INVALID ? 0 : Keycode;
    }
}

static void
WlKeymap(uint32_t Format, int Fd, uint32_t Size)
{
    if (Fd < 0)
        return;

    if (Format != KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
        close(Fd);
        return;
    }

    char* Map = (char*)mmap(nullptr, Size, PROT_READ, MAP_PRIVATE, Fd, 0);
    close(Fd);
    if (Map == MAP_FAILED)
        return;

    xkb_keymap* Keymap = xkb_keymap_new_from_buffer(WinState->XkbCtx, Map, strnlen(Map, Size), XKB_KEYMAP_FORMAT_TEXT_V1,
                                                    XKB_KEYMAP_COMPILE_NO_FLAGS);
    munmap(Map, Size);
    if (!Keymap)
        return;

    xkb_state* State = xkb_state_new(Keymap);
    if (!State) {
        xkb_keymap_unref(Keymap);
        return;
    }

    if (WinState->XkbState)
        xkb_state_unref(WinState->XkbState);

    if (WinState->XkbKeymap)
        xkb_keymap_unref(WinState->XkbKeymap);

    WinState->XkbKeymap = Keymap;
    WinState->XkbState = State;
    WlRefreshKeyCodes();
}

static void
WlKeyEvent(uint32_t Keycode, bool Down, bool Repeat)
{
    window_event* E = WlPushEvent(Down ? WindowEvent_KeyDown : WindowEvent_KeyUp);
    E->Keycode = Keycode;
    E->Repeat = Repeat;

    for (uint32_t i = 1; i < KEY_COUNT; ++i) {
        if (WinState->KeyCodes[i] == Keycode)
            E->Key = (key)i;
    }

    if (E->Key == Key_Unknown && WinState->XkbState)
        E->Key = XkbKeypadKey(xkb_state_key_get_one_sym(WinState->XkbState, Keycode));

    if (Keycode < COUNT(WinState->KeysDown))
        WinState->KeysDown[Keycode] = Down;

    uint32_t Modifier = 0;
    key Other = Key_Unknown;

    switch (E->Key) {
    case Key_LeftShift: {
        Modifier = WindowModifier_Shift;
        Other = Key_RightShift;
    } break;

    case Key_RightShift: {
        Modifier = WindowModifier_Shift;
        Other = Key_LeftShift;
    } break;

    case Key_LeftCtrl: {
        Modifier = WindowModifier_Ctrl;
        Other = Key_RightCtrl;
    } break;

    case Key_RightCtrl: {
        Modifier = WindowModifier_Ctrl;
        Other = Key_LeftCtrl;
    } break;

    case Key_LeftAlt: {
        Modifier = WindowModifier_Alt;
        Other = Key_RightAlt;
    } break;

    case Key_RightAlt: {
        Modifier = WindowModifier_Alt;
        Other = Key_LeftAlt;
    } break;

    default: {
    } break;
    }

    uint32_t OtherCode = WinState->KeyCodes[Other];
    bool OtherDown = Other != Key_Unknown && OtherCode < COUNT(WinState->KeysDown) && WinState->KeysDown[OtherCode];

    if (Down)
        E->Modifiers |= Modifier;
    else if (!OtherDown)
        E->Modifiers &= ~Modifier;

    if (E->Key == Key_CapsLock && Down && !Repeat)
        E->Modifiers ^= WindowModifier_CapsLock;
}

static void
WlKey(uint32_t Key, uint32_t State)
{
    uint32_t Keycode = Key + 8;
    bool Down = State == KEYBOARD_KEY_STATE_PRESSED;
    WlKeyEvent(Keycode, Down, false);

    bool Repeats = WinState->XkbKeymap && xkb_keymap_key_repeats(WinState->XkbKeymap, Keycode);
    if (Down && Repeats && WinState->RepeatRate > 0) {
        WinState->RepeatKeycode = Keycode;
        WinState->RepeatAt = GetMonoTimeMicros() + (uint64_t)WinState->RepeatDelay * 1000;
    } else if (!Down && Keycode == WinState->RepeatKeycode) {
        WinState->RepeatKeycode = 0;
    }
}

static void
WlButton(uint32_t Button, uint32_t State)
{
    mouse_button Mapped = MouseButton_None;

    switch (Button) {
    case BTN_LEFT: {
        Mapped = MouseButton_Left;
    } break;

    case BTN_RIGHT: {
        Mapped = MouseButton_Right;
    } break;

    case BTN_MIDDLE: {
        Mapped = MouseButton_Middle;
    } break;

    default: {
        return;
    } break;
    }

    bool Down = State == POINTER_BUTTON_STATE_PRESSED;
    if (Down)
        WinState->Buttons |= 1u << Mapped;
    else
        WinState->Buttons &= ~(1u << Mapped);

    window_event* E = WlPushMouse(Down ? WindowEvent_MouseDown : WindowEvent_MouseUp);
    E->Mouse.Button = Mapped;
}

static void
WlPushWheel(int32_t Wheel)
{
    window_event* E = WlPushMouse(WindowEvent_MouseWheel);
    E->Mouse.Wheel = Wheel;
}

#define WAYLAND_SCROLL_STEP 15.0

static void
WlAxis(uint32_t Axis, double Value)
{
    bool Continuous = WinState->AxisSource == POINTER_AXIS_SOURCE_FINGER ||
                      WinState->AxisSource == POINTER_AXIS_SOURCE_CONTINUOUS;
    if (Axis != POINTER_AXIS_VERTICAL || !Continuous)
        return;

    WinState->Scroll += Value;

    for (; WinState->Scroll >= WAYLAND_SCROLL_STEP; WinState->Scroll -= WAYLAND_SCROLL_STEP)
        WlPushWheel(-1);

    for (; WinState->Scroll <= -WAYLAND_SCROLL_STEP; WinState->Scroll += WAYLAND_SCROLL_STEP)
        WlPushWheel(1);
}

#define WAYLAND_WHEEL_STEP 120

static void
WlAxisValue120(uint32_t Axis, int32_t Value)
{
    if (Axis != POINTER_AXIS_VERTICAL)
        return;

    WinState->Wheel += Value;

    for (; WinState->Wheel >= WAYLAND_WHEEL_STEP; WinState->Wheel -= WAYLAND_WHEEL_STEP)
        WlPushWheel(-1);

    for (; WinState->Wheel <= -WAYLAND_WHEEL_STEP; WinState->Wheel += WAYLAND_WHEEL_STEP)
        WlPushWheel(1);
}

static void
WlSendCursor()
{
    if (!WinState->CursorManager || !WinState->Pointer || !WinState->EnterSerial)
        return;

    wayland_buffer* Cmd = &WinState->WaylandCmd;
    if (!WinState->CursorDevice) {
        WinState->CursorDevice = WaylandNew(&WinState->Conn, Wayland_CursorShapeDevice, nullptr);
        WAYLAND_PUSH(Cmd, WinState->CursorManager, CURSOR_SHAPE_MANAGER_GET_POINTER, WIRE_UINT(WinState->CursorDevice),
                     WIRE_UINT(WinState->Pointer));
    }

    uint32_t Shape = WinState->Cursor == WindowCursor_ResizeColumn ? CURSOR_SHAPE_COL_RESIZE : CURSOR_SHAPE_DEFAULT;
    WAYLAND_PUSH(Cmd, WinState->CursorDevice, CURSOR_SHAPE_DEVICE_SET_SHAPE, WIRE_UINT(WinState->EnterSerial),
                 WIRE_UINT(Shape));
    WaylandSubmit(&WinState->Conn, Cmd);
}

static void
WlSeatCapabilities(uint32_t Capabilities)
{
    wayland_buffer* Cmd = &WinState->WaylandCmd;
    bool Keyboard = Capabilities & SEAT_CAPABILITY_KEYBOARD;
    if (Keyboard && !WinState->Keyboard) {
        WinState->Keyboard = WaylandNew(&WinState->Conn, Wayland_Keyboard, nullptr);
        WAYLAND_PUSH(Cmd, WinState->Seat, SEAT_GET_KEYBOARD, WIRE_UINT(WinState->Keyboard));
    } else if (!Keyboard && WinState->Keyboard) {
        WaylandDestroy(&WinState->Conn, WinState->Keyboard);
        WinState->Keyboard = 0;
        WinState->RepeatKeycode = 0;
    }

    bool Pointer = Capabilities & SEAT_CAPABILITY_POINTER;
    if (Pointer && !WinState->Pointer) {
        WinState->Pointer = WaylandNew(&WinState->Conn, Wayland_Pointer, nullptr);
        WAYLAND_PUSH(Cmd, WinState->Seat, SEAT_GET_POINTER, WIRE_UINT(WinState->Pointer));
    } else if (!Pointer && WinState->Pointer) {
        if (WinState->CursorDevice) {
            WAYLAND_PUSH(Cmd, WinState->CursorDevice, CURSOR_SHAPE_DEVICE_DESTROY);
            WaylandDestroy(&WinState->Conn, WinState->CursorDevice);
            WinState->CursorDevice = 0;
        }

        WaylandDestroy(&WinState->Conn, WinState->Pointer);
        WinState->Pointer = 0;
        WinState->EnterSerial = 0;
        WinState->Buttons = 0;
    }

    WaylandSubmit(&WinState->Conn, Cmd);
}

static void
WlDestroyOffer(uint32_t Selection, uint32_t Offer)
{
    if (!Offer)
        return;

    wayland_buffer* Cmd = &WinState->WaylandCmd;
    WAYLAND_PUSH(Cmd, Offer, Selection == WindowClipboard_Clipboard ? DATA_OFFER_DESTROY : PRIMARY_OFFER_DESTROY);
    WaylandSubmit(&WinState->Conn, Cmd);
    WaylandDestroy(&WinState->Conn, Offer);
}

static void
WlOfferMime(uint32_t Selection, uint32_t Offer, char* Mime)
{
    if (!Mime || Offer != WinState->Introduced[Selection])
        return;

    for (uint32_t i = 0; i < COUNT(WlTextMimes); ++i) {
        uint32_t Rank = i + 1;
        bool Better = !WinState->IntroducedMime[Selection] || Rank < WinState->IntroducedMime[Selection];
        if (Better && !strcmp(Mime, WlTextMimes[i]))
            WinState->IntroducedMime[Selection] = Rank;
    }
}

static void
WlIntroduceOffer(uint32_t Selection, uint32_t Offer)
{
    WlDestroyOffer(Selection, WinState->Introduced[Selection]);
    WinState->Introduced[Selection] = Offer;
    WinState->IntroducedMime[Selection] = 0;
    if (Offer)
        WaylandAdopt(&WinState->Conn, Offer, Selection == WindowClipboard_Clipboard ? Wayland_DataOffer : Wayland_PrimaryOffer,
                     nullptr);
}

static void
WlSelectOffer(uint32_t Selection, uint32_t Offer)
{
    if (WinState->Offers[Selection] != Offer)
        WlDestroyOffer(Selection, WinState->Offers[Selection]);

    WinState->Offers[Selection] = Offer;
    WinState->OfferMime[Selection] = 0;

    if (Offer && Offer == WinState->Introduced[Selection])
        WinState->OfferMime[Selection] = WinState->IntroducedMime[Selection];

    if (Offer == WinState->Introduced[Selection])
        WinState->Introduced[Selection] = 0;
}

static void
WlStopSend(wayland_send* Send)
{
    close(Send->Fd);
    Send->Fd = -1;
}

#define WAYLAND_TRANSFER_TIMEOUT_US 5000000ull

static void
WlStartSend(uint32_t Selection, char* Mime, int Fd)
{
    if (Fd < 0)
        return;

    wayland_clipboard* C = WinState->Clipboard;
    bool Text = false;

    for (uint32_t i = 0; Mime && i < COUNT(WlTextMimes); ++i)
        Text |= !strcmp(Mime, WlTextMimes[i]);

    for (uint32_t i = 0; C && Text && i < WAYLAND_SENDS_CAPACITY; ++i) {
        wayland_send* Send = &C->Sends[i];
        if (Send->Fd >= 0)
            continue;

        if (fcntl(Fd, F_SETFL, fcntl(Fd, F_GETFL) | O_NONBLOCK) != 0)
            break;

        *Send = wayland_send{Fd, Selection, 0, GetMonoTimeMicros() + WAYLAND_TRANSFER_TIMEOUT_US};

        return;
    }

    close(Fd);
}

static void
WlCancelSource(uint32_t Selection, uint32_t Source)
{
    if (!Source || Source != WinState->Sources[Selection])
        return;

    wayland_buffer* Cmd = &WinState->WaylandCmd;
    WAYLAND_PUSH(Cmd, Source, Selection == WindowClipboard_Clipboard ? DATA_SOURCE_DESTROY : PRIMARY_SOURCE_DESTROY);
    WaylandSubmit(&WinState->Conn, Cmd);
    WaylandDestroy(&WinState->Conn, Source);
    WinState->Sources[Selection] = 0;
}

static void
WlInitDevices()
{
    if (!WinState->Seat)
        return;

    wayland_buffer* Cmd = &WinState->WaylandCmd;
    if (WinState->DataManager && !WinState->DataDevice) {
        WinState->DataDevice = WaylandNew(&WinState->Conn, Wayland_DataDevice, nullptr);
        WAYLAND_PUSH(Cmd, WinState->DataManager, DATA_DEVICE_MANAGER_GET_DATA_DEVICE, WIRE_UINT(WinState->DataDevice),
                     WIRE_UINT(WinState->Seat));
    }

    if (WinState->PrimaryManager && !WinState->PrimaryDevice) {
        WinState->PrimaryDevice = WaylandNew(&WinState->Conn, Wayland_PrimaryDevice, nullptr);
        WAYLAND_PUSH(Cmd, WinState->PrimaryManager, PRIMARY_MANAGER_GET_DEVICE, WIRE_UINT(WinState->PrimaryDevice),
                     WIRE_UINT(WinState->Seat));
    }

    WaylandSubmit(&WinState->Conn, Cmd);
}

#define WAYLAND_SEAT_VERSION 8u

static void
WlRegistryGlobal(uint32_t Name, char* Interface, uint32_t Version)
{
    if (!Interface)
        return;

    wayland* W = &WinState->Conn;
    wayland_buffer* Cmd = &WinState->WaylandCmd;
    uint32_t R = WinState->Registry;

    if (!strcmp(Interface, "wl_compositor")) {
        WinState->Compositor = WaylandBind(W, Cmd, R, Name, Interface, MIN(Version, 4u), Wayland_Compositor, nullptr);
    } else if (!strcmp(Interface, "xdg_wm_base")) {
        WinState->WmBase = WaylandBind(W, Cmd, R, Name, Interface, MIN(Version, 6u), Wayland_XdgWmBase, nullptr);
    } else if (!strcmp(Interface, "wl_seat") && !WinState->Seat) {
        WinState->Seat = WaylandBind(W, Cmd, R, Name, Interface, MIN(Version, WAYLAND_SEAT_VERSION), Wayland_Seat, nullptr);
    } else if (!strcmp(Interface, "wl_output") && WinState->OutputsCount < WAYLAND_OUTPUTS_CAPACITY) {
        wayland_output* Output = &WinState->Outputs[WinState->OutputsCount++];
        *Output = wayland_output{};
        Output->Name = Name;
        Output->Id = WaylandBind(W, Cmd, R, Name, Interface, MIN(Version, 2u), Wayland_Output, nullptr);
    } else if (!strcmp(Interface, "wl_data_device_manager")) {
        WinState->DataManager = WaylandBind(W, Cmd, R, Name, Interface, MIN(Version, 3u), Wayland_DataDeviceManager, nullptr);
    } else if (!strcmp(Interface, "zwp_primary_selection_device_manager_v1")) {
        WinState->PrimaryManager = WaylandBind(W, Cmd, R, Name, Interface, 1, Wayland_PrimaryManager, nullptr);
    } else if (!strcmp(Interface, "zwp_linux_dmabuf_v1") && Version >= 3) {
        WinState->Dmabuf = WaylandBind(W, Cmd, R, Name, Interface, 3, Wayland_Dmabuf, nullptr);
    } else if (!strcmp(Interface, "wp_presentation")) {
        WinState->Presentation = WaylandBind(W, Cmd, R, Name, Interface, 1, Wayland_Presentation, nullptr);
    } else if (!strcmp(Interface, "wp_cursor_shape_manager_v1")) {
        WinState->CursorManager = WaylandBind(W, Cmd, R, Name, Interface, 1, Wayland_CursorShapeManager, nullptr);
    }

    WaylandSubmit(W, Cmd);
}

static void
WlRegistryGlobalRemove(uint32_t Name)
{
    for (uint32_t i = 0; i < WinState->OutputsCount; ++i) {
        wayland_output* Output = &WinState->Outputs[i];
        if (Output->Name != Name)
            continue;

        if (WinState->Entered == Output->Id)
            WinState->Entered = 0;

        WaylandDestroy(&WinState->Conn, Output->Id);
        *Output = WinState->Outputs[--WinState->OutputsCount];
        break;
    }
}

static void
WlApplySize()
{
    WinState->LogicalWidth = WinState->PendingWidth ? WinState->PendingWidth : WinState->Config.Width;
    WinState->LogicalHeight = WinState->PendingHeight ? WinState->PendingHeight : WinState->Config.Height;

    if (WinState->Config.MaxSize && !WinState->PendingFullscreen) {
        WinState->LogicalWidth = MIN(WinState->LogicalWidth, WinState->Config.Width);
        WinState->LogicalHeight = MIN(WinState->LogicalHeight, WinState->Config.Height);
    }

    uint32_t Width = WinState->LogicalWidth * MAX(WinState->BufferScale, 1u);
    uint32_t Height = WinState->LogicalHeight * MAX(WinState->BufferScale, 1u);
    bool Resized = Width != WinState->Width || Height != WinState->Height;

    WinState->Width = Width;
    WinState->Height = Height;
    WinState->Fullscreen = WinState->PendingFullscreen;

    if (Resized && WinState->Configured)
        WlPushEvent(WindowEvent_Resize);
}

static void
WlXdgSurfaceConfigure(uint32_t Serial)
{
    wayland_buffer* Cmd = &WinState->WaylandCmd;
    WAYLAND_PUSH(Cmd, WinState->XdgSurface, XDG_SURFACE_ACK_CONFIGURE, WIRE_UINT(Serial));
    WaylandSubmit(&WinState->Conn, Cmd);

    WlUpdateBufferScale();
    WlApplySize();
    WinState->Configured = true;

    if (WinState->Suspended == WinState->PendingSuspended)
        return;

    WinState->Suspended = WinState->PendingSuspended;
    WlPushEvent(WindowEvent_Visibility)->Visible = !WinState->Suspended;
}

static void
WlToplevelConfigure(wayland_message* M)
{
    int32_t Width = WaylandInt(M);
    int32_t Height = WaylandInt(M);
    WinState->PendingWidth = (uint32_t)MAX(Width, 0);
    WinState->PendingHeight = (uint32_t)MAX(Height, 0);
    WinState->PendingFullscreen = false;
    WinState->PendingSuspended = false;

    uint32_t Size = 0;
    uint32_t* States = (uint32_t*)WaylandArray(M, &Size);
    for (uint32_t i = 0; i < Size / 4; ++i) {
        if (States[i] == XDG_TOPLEVEL_STATE_FULLSCREEN)
            WinState->PendingFullscreen = true;

        if (States[i] == XDG_TOPLEVEL_STATE_SUSPENDED)
            WinState->PendingSuspended = true;
    }
}

static void
WlPresented(wayland_message* M)
{
    uint64_t Seconds = (uint64_t)WaylandUint(M) << 32;
    Seconds |= WaylandUint(M);
    uint64_t At = Seconds * 1'000'000'000ull + WaylandUint(M);
    uint32_t RefreshNs = WaylandUint(M);
    if (M->Bad)
        return;

    timespec Clock{};
    uint64_t Now = 0;
    if (clock_gettime((clockid_t)WinState->PresentClock, &Clock) == 0)
        Now = (uint64_t)Clock.tv_sec * 1'000'000'000ull + (uint64_t)Clock.tv_nsec;

    int64_t MonoNow = (int64_t)GetMonoTimeMicros();
    int64_t OffsetUs = (int64_t)(At - Now) / 1000;
    WinState->DisplayedAt = At && Now && MonoNow + OffsetUs > 0 ? (uint64_t)(MonoNow + OffsetUs) : 0;
    WinState->DisplayedFrame = (uint64_t)(uintptr_t)M->Data;
    WinState->DisplayedRefreshNs = RefreshNs;
}

#define DRM_FORMAT_XRGB8888 0x34325258u

static void
WlHandle(wayland_message* M)
{
    wayland* W = &WinState->Conn;

    switch (M->Kind) {
    case Wayland_Callback: {
        if (M->Object == WinState->FrameCallback) {
            WinState->FrameCallback = 0;
            WinState->FrameDoneAt = GetMonoTimeMicros();
        } else if (M->Data) {
            *(bool*)M->Data = true;
        }
    } break;

    case Wayland_Presentation: {
        if (M->Opcode == PRESENTATION_CLOCK_ID)
            WinState->PresentClock = WaylandUint(M);
    } break;

    case Wayland_Feedback: {
        if (M->Opcode == FEEDBACK_PRESENTED)
            WlPresented(M);
    } break;

    case Wayland_Registry: {
        if (M->Opcode == REGISTRY_GLOBAL) {
            uint32_t Name = WaylandUint(M);
            char* Interface = WaylandString(M);
            uint32_t Version = WaylandUint(M);
            WlRegistryGlobal(Name, Interface, Version);
        } else if (M->Opcode == REGISTRY_GLOBAL_REMOVE) {
            WlRegistryGlobalRemove(WaylandUint(M));
        }
    } break;

    case Wayland_XdgWmBase: {
        if (M->Opcode == XDG_WM_BASE_PING) {
            wayland_buffer* Cmd = &WinState->WaylandCmd;
            WAYLAND_PUSH(Cmd, WinState->WmBase, XDG_WM_BASE_PONG, WIRE_UINT(WaylandUint(M)));
            WaylandSubmit(&WinState->Conn, Cmd);
        }
    } break;

    case Wayland_Seat: {
        if (M->Opcode == SEAT_CAPABILITIES)
            WlSeatCapabilities(WaylandUint(M));
    } break;

    case Wayland_Output: {
        wayland_output* Output = WlFindOutput(M->Object);
        if (!Output)
            break;

        if (M->Opcode == OUTPUT_GEOMETRY) {
            WaylandInt(M);
            WaylandInt(M);
            Output->MmWidth = WaylandInt(M);
            WaylandInt(M);
            Output->Subpixel = WaylandInt(M);
        } else if (M->Opcode == OUTPUT_MODE) {
            uint32_t Flags = WaylandUint(M);
            int32_t Width = WaylandInt(M);
            int32_t Height = WaylandInt(M);
            int32_t Refresh = WaylandInt(M);
            if (Flags & OUTPUT_MODE_CURRENT) {
                Output->Width = Width;
                Output->Height = Height;
                Output->Refresh = Refresh;
            }
        } else if (M->Opcode == OUTPUT_SCALE) {
            int32_t Scale = WaylandInt(M);
            Output->Scale = MAX(Scale, 1);
        } else if (M->Opcode == OUTPUT_DONE) {
            WlUpdateBufferScale();
        }
    } break;

    case Wayland_Keyboard: {
        switch (M->Opcode) {
        case KEYBOARD_KEYMAP: {
            uint32_t Format = WaylandUint(M);
            uint32_t Size = WaylandUint(M);
            WlKeymap(Format, WaylandFd(W), Size);
        } break;

        case KEYBOARD_ENTER: {
            WinState->Serial = WaylandUint(M);
            window_event* E = WlPushEvent(WindowEvent_Focus);
            E->Focused = true;
        } break;

        case KEYBOARD_LEAVE: {
            memset(WinState->KeysDown, 0, sizeof(WinState->KeysDown));
            WinState->RepeatKeycode = 0;
            window_event* E = WlPushEvent(WindowEvent_Focus);
            E->Focused = false;
        } break;

        case KEYBOARD_KEY: {
            WinState->Serial = WaylandUint(M);
            WaylandUint(M);
            uint32_t Key = WaylandUint(M);
            WlKey(Key, WaylandUint(M));
        } break;

        case KEYBOARD_MODIFIERS: {
            WaylandUint(M);
            WinState->Mods.Depressed = WaylandUint(M);
            WinState->Mods.Latched = WaylandUint(M);
            WinState->Mods.Locked = WaylandUint(M);
            WinState->Mods.Group = WaylandUint(M);
        } break;

        case KEYBOARD_REPEAT_INFO: {
            WinState->RepeatRate = WaylandInt(M);
            WinState->RepeatDelay = WaylandInt(M);
            if (WinState->RepeatRate <= 0)
                WinState->RepeatKeycode = 0;
        } break;

        default: {
        } break;
        }
    } break;

    case Wayland_Pointer: {
        switch (M->Opcode) {
        case POINTER_ENTER: {
            WinState->Serial = WaylandUint(M);
            WinState->EnterSerial = WinState->Serial;
            WlSendCursor();
            WaylandUint(M);
            WinState->PointerX = (int32_t)WaylandFixed(M);
            WinState->PointerY = (int32_t)WaylandFixed(M);
            WlPushMouse(WindowEvent_MouseMove);
        } break;

        case POINTER_MOTION: {
            WaylandUint(M);
            WinState->PointerX = (int32_t)WaylandFixed(M);
            WinState->PointerY = (int32_t)WaylandFixed(M);
            WlPushMouse(WindowEvent_MouseMove);
        } break;

        case POINTER_BUTTON: {
            WinState->Serial = WaylandUint(M);
            WaylandUint(M);
            uint32_t Button = WaylandUint(M);
            WlButton(Button, WaylandUint(M));
        } break;

        case POINTER_AXIS: {
            WaylandUint(M);
            uint32_t Axis = WaylandUint(M);
            WlAxis(Axis, WaylandFixed(M));
        } break;

        case POINTER_FRAME: {
            WinState->AxisSource = UINT32_MAX;
        } break;

        case POINTER_AXIS_SOURCE: {
            WinState->AxisSource = WaylandUint(M);
        } break;

        case POINTER_AXIS_STOP: {
            WaylandUint(M);
            if (WaylandUint(M) == POINTER_AXIS_VERTICAL)
                WinState->Scroll = 0;
        } break;

        case POINTER_AXIS_DISCRETE: {
            uint32_t Axis = WaylandUint(M);
            WlAxisValue120(Axis, WaylandInt(M) * WAYLAND_WHEEL_STEP);
        } break;

        case POINTER_AXIS_VALUE120: {
            uint32_t Axis = WaylandUint(M);
            WlAxisValue120(Axis, WaylandInt(M));
        } break;

        default: {
        } break;
        }
    } break;

    case Wayland_Surface: {
        if (M->Opcode == SURFACE_ENTER) {
            WinState->Entered = WaylandUint(M);
            WlUpdateBufferScale();
        } else if (M->Opcode == SURFACE_LEAVE && WaylandUint(M) == WinState->Entered) {
            WinState->Entered = 0;
        }
    } break;

    case Wayland_XdgSurface: {
        if (M->Opcode == XDG_SURFACE_CONFIGURE)
            WlXdgSurfaceConfigure(WaylandUint(M));
    } break;

    case Wayland_XdgToplevel: {
        if (M->Opcode == XDG_TOPLEVEL_CONFIGURE)
            WlToplevelConfigure(M);
        else if (M->Opcode == XDG_TOPLEVEL_CLOSE)
            WlPushEvent(WindowEvent_Quit);
    } break;

    case Wayland_DataDevice: {
        if (M->Opcode == DATA_DEVICE_DATA_OFFER) {
            WlIntroduceOffer(WindowClipboard_Clipboard, WaylandUint(M));
        } else if (M->Opcode == DATA_DEVICE_ENTER) {
            WaylandUint(M);
            WaylandUint(M);
            WaylandFixed(M);
            WaylandFixed(M);
            uint32_t Offer = WaylandUint(M);
            if (Offer && Offer == WinState->Introduced[WindowClipboard_Clipboard])
                WlIntroduceOffer(WindowClipboard_Clipboard, 0);
        } else if (M->Opcode == DATA_DEVICE_SELECTION) {
            WlSelectOffer(WindowClipboard_Clipboard, WaylandUint(M));
        }
    } break;

    case Wayland_DataOffer: {
        if (M->Opcode == DATA_OFFER_OFFER)
            WlOfferMime(WindowClipboard_Clipboard, M->Object, WaylandString(M));
    } break;

    case Wayland_DataSource: {
        if (M->Opcode == DATA_SOURCE_SEND) {
            char* Mime = WaylandString(M);
            WlStartSend(WindowClipboard_Clipboard, Mime, WaylandFd(W));
        } else if (M->Opcode == DATA_SOURCE_CANCELLED) {
            WlCancelSource(WindowClipboard_Clipboard, M->Object);
        }
    } break;

    case Wayland_PrimaryDevice: {
        if (M->Opcode == PRIMARY_DEVICE_DATA_OFFER)
            WlIntroduceOffer(WindowClipboard_Primary, WaylandUint(M));
        else if (M->Opcode == PRIMARY_DEVICE_SELECTION)
            WlSelectOffer(WindowClipboard_Primary, WaylandUint(M));
    } break;

    case Wayland_PrimaryOffer: {
        if (M->Opcode == PRIMARY_OFFER_OFFER)
            WlOfferMime(WindowClipboard_Primary, M->Object, WaylandString(M));
    } break;

    case Wayland_PrimarySource: {
        if (M->Opcode == PRIMARY_SOURCE_SEND) {
            char* Mime = WaylandString(M);
            WlStartSend(WindowClipboard_Primary, Mime, WaylandFd(W));
        } else if (M->Opcode == PRIMARY_SOURCE_CANCELLED) {
            WlCancelSource(WindowClipboard_Primary, M->Object);
        }
    } break;

    case Wayland_Dmabuf: {
        if (M->Opcode != DMABUF_MODIFIER)
            break;

        uint32_t Format = WaylandUint(M);
        uint64_t High = WaylandUint(M);
        uint64_t Modifier = (High << 32) | WaylandUint(M);
        if (Format != DRM_FORMAT_XRGB8888 || WinState->ModifiersCount >= WAYLAND_MODIFIERS_CAPACITY)
            break;

        if (!WinState->ModifiersCount && WinState->Configured)
            WlPushEvent(WindowEvent_Resize);

        WinState->Modifiers[WinState->ModifiersCount++] = Modifier;
    } break;

    case Wayland_Buffer: {
        if (M->Opcode == BUFFER_RELEASE && M->Data)
            *(bool*)M->Data = false;
    } break;

    default: {
    } break;
    }
}

static void
WinInitNativeClipboard()
{
    WinState->Clipboard = PUSH_ALLOC(&PermanentAlloc, wayland_clipboard, 1);
    WinState->Clipboard->PasteFd = -1;

    for (uint32_t i = 0; i < WAYLAND_SENDS_CAPACITY; ++i)
        WinState->Clipboard->Sends[i].Fd = -1;
}

static bool
WinWriteClipboard(byteview Bytes, window_clipboard Selection)
{
    wayland_clipboard* C = WinState->Clipboard;
    bool Primary = Selection == WindowClipboard_Primary;
    if (Primary ? !WinState->PrimaryDevice : !WinState->DataDevice)
        return false;

    for (uint32_t i = 0; i < WAYLAND_SENDS_CAPACITY; ++i) {
        if (C->Sends[i].Fd >= 0 && C->Sends[i].Selection == (uint32_t)Selection)
            WlStopSend(&C->Sends[i]);
    }

    if (Bytes.Size)
        memcpy(C->Bytes[Selection], Bytes.Data, Bytes.Size);

    C->Size[Selection] = (uint32_t)Bytes.Size;

    uint32_t Old = WinState->Sources[Selection];
    uint32_t Source = 0;
    wayland_buffer* Cmd = &WinState->WaylandCmd;

    if (Primary) {
        Source = WaylandNew(&WinState->Conn, Wayland_PrimarySource, nullptr);
        WAYLAND_PUSH(Cmd, WinState->PrimaryManager, PRIMARY_MANAGER_CREATE_SOURCE, WIRE_UINT(Source));

        for (uint32_t i = 0; i < COUNT(WlTextMimes); ++i)
            WAYLAND_PUSH(Cmd, Source, PRIMARY_SOURCE_OFFER, WIRE_STRING(WlTextMimes[i]));

        WAYLAND_PUSH(Cmd, WinState->PrimaryDevice, PRIMARY_DEVICE_SET_SELECTION, WIRE_UINT(Source),
                     WIRE_UINT(WinState->Serial));
    } else {
        Source = WaylandNew(&WinState->Conn, Wayland_DataSource, nullptr);
        WAYLAND_PUSH(Cmd, WinState->DataManager, DATA_DEVICE_MANAGER_CREATE_DATA_SOURCE, WIRE_UINT(Source));

        for (uint32_t i = 0; i < COUNT(WlTextMimes); ++i)
            WAYLAND_PUSH(Cmd, Source, DATA_SOURCE_OFFER, WIRE_STRING(WlTextMimes[i]));

        WAYLAND_PUSH(Cmd, WinState->DataDevice, DATA_DEVICE_SET_SELECTION, WIRE_UINT(Source),
                     WIRE_UINT(WinState->Serial));
    }

    WaylandSubmit(&WinState->Conn, Cmd);
    WlCancelSource(Selection, Old);
    WinState->Sources[Selection] = Source;
    WlFlush();

    return true;
}

static bool
WinReadNativeClipboard(window_clipboard Selection)
{
    wayland_clipboard* C = WinState->Clipboard;
    uint32_t Offer = WinState->Offers[Selection];
    uint32_t Mime = WinState->OfferMime[Selection];

    if (WinState->Sources[Selection]) {
        memcpy(WinState->ClipboardData->Bytes, C->Bytes[Selection], C->Size[Selection]);
        WinState->ClipboardData->Size = C->Size[Selection];
        WinFinishClipboard(true);

        return true;
    }

    int Pipe[2]{-1, -1};
    if (!Offer || !Mime || pipe2(Pipe, O_CLOEXEC) != 0) {
        WinFinishClipboard(false);
        return true;
    }

    fcntl(Pipe[0], F_SETFL, O_NONBLOCK);

    uint32_t Receive = Selection == WindowClipboard_Clipboard ? DATA_OFFER_RECEIVE : PRIMARY_OFFER_RECEIVE;
    wayland_buffer* Cmd = &WinState->WaylandCmd;
    WAYLAND_PUSH(Cmd, Offer, Receive, WIRE_STRING(WlTextMimes[Mime - 1]), WIRE_FD(Pipe[1]));
    WaylandSubmit(&WinState->Conn, Cmd);
    WlFlush();
    close(Pipe[1]);

    C->PasteFd = Pipe[0];
    C->PasteDeadline = GetMonoTimeMicros() + WAYLAND_TRANSFER_TIMEOUT_US;

    return true;
}

static void
WlFinishPaste(bool Success)
{
    close(WinState->Clipboard->PasteFd);
    WinState->Clipboard->PasteFd = -1;
    WinFinishClipboard(Success);
}

static void
WlProgressPaste()
{
    wayland_clipboard* C = WinState->Clipboard;
    if (C->PasteFd < 0)
        return;

    for (;;) {
        uint8_t Extra;
        uint32_t Room = WINDOW_CLIPBOARD_CAPACITY - WinState->ClipboardData->Size;
        uint8_t* At = Room ? WinState->ClipboardData->Bytes + WinState->ClipboardData->Size : &Extra;
        ssize_t Size = read(C->PasteFd, At, Room ? Room : 1);

        if (!Size) {
            WlFinishPaste(true);
            return;
        }

        if (Size < 0 && errno == EINTR)
            continue;

        if (Size < 0 && errno == EAGAIN)
            break;

        if (Size < 0 || !Room) {
            WlFinishPaste(false);
            return;
        }

        WinState->ClipboardData->Size += (uint32_t)Size;
    }

    if (GetMonoTimeMicros() >= C->PasteDeadline)
        WlFinishPaste(false);
}

static void
WlProgressSends()
{
    wayland_clipboard* C = WinState->Clipboard;
    uint64_t Now = GetMonoTimeMicros();

    for (uint32_t i = 0; i < WAYLAND_SENDS_CAPACITY; ++i) {
        wayland_send* Send = &C->Sends[i];
        if (Send->Fd < 0)
            continue;

        uint32_t Size = C->Size[Send->Selection];

        while (Send->Offset < Size) {
            ssize_t Written = write(Send->Fd, C->Bytes[Send->Selection] + Send->Offset, Size - Send->Offset);
            if (Written < 0 && errno == EINTR)
                continue;

            if (Written <= 0)
                break;

            Send->Offset += (uint32_t)Written;
        }

        bool Blocked = Send->Offset < Size && errno == EAGAIN && Now < Send->Deadline;
        if (!Blocked)
            WlStopSend(Send);
    }
}

static void
WinProgressClipboard()
{
    if (!WinState->Clipboard)
        return;

    WlProgressPaste();
    WlProgressSends();
}

static void
WlProcess()
{
    wayland_message M;
    while (WaylandNext(&WinState->Conn, &M))
        WlHandle(&M);

    if (WinState->Conn.Failed)
        WlFail();
}

static void
WlDispatch(int Timeout, pollfd* Source)
{
    if (WinState->Failed)
        return;

    WlProcess();
    WlFlush();

    pollfd Fds[3 + WAYLAND_SENDS_CAPACITY]{};
    Fds[0] = pollfd{WinState->Conn.Fd, POLLIN, 0};
    Fds[1] = Source ? *Source : pollfd{-1, 0, 0};
    Fds[2] = pollfd{WinState->Clipboard ? WinState->Clipboard->PasteFd : -1, POLLIN, 0};

    for (uint32_t i = 0; i < WAYLAND_SENDS_CAPACITY; ++i)
        Fds[3 + i] = pollfd{WinState->Clipboard ? WinState->Clipboard->Sends[i].Fd : -1, POLLOUT, 0};

    poll(Fds, COUNT(Fds), Timeout);

    if (Fds[0].revents & (POLLIN | POLLERR | POLLHUP))
        WaylandRead(&WinState->Conn);

    WlProcess();
    WinProgressClipboard();
}

static void
WlRoundtrip()
{
    bool Done = false;
    uint32_t Callback = WaylandNew(&WinState->Conn, Wayland_Callback, &Done);
    wayland_buffer* Cmd = &WinState->WaylandCmd;
    WAYLAND_PUSH(Cmd, 1, DISPLAY_SYNC, WIRE_UINT(Callback));
    WaylandSubmit(&WinState->Conn, Cmd);

    while (!Done && !WinState->Failed)
        WlDispatch(-1, nullptr);

    ASSERT_ALWAYS(!WinState->Failed, "wayland connection failed");
}

static void
Init2()
{
    ASSERT_ALWAYS(WaylandConnect(&WinState->Conn, nullptr), "could not connect to wayland compositor");
    WinState->AxisSource = UINT32_MAX;
    WinState->PresentClock = CLOCK_MONOTONIC;

    WinState->XkbCtx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    ASSERT_ALWAYS(WinState->XkbCtx);

    WinState->Registry = WaylandNew(&WinState->Conn, Wayland_Registry, nullptr);
    wayland_buffer* Cmd = &WinState->WaylandCmd;
    WAYLAND_PUSH(Cmd, 1, DISPLAY_GET_REGISTRY, WIRE_UINT(WinState->Registry));
    WaylandSubmit(&WinState->Conn, Cmd);

    WlRoundtrip();
    ASSERT_ALWAYS(WinState->Compositor && WinState->WmBase, "wayland compositor lacks wl_compositor or xdg_wm_base");
    WlInitDevices();
    WlRoundtrip();
}

static xkb_context*
WinGetXkbContext()
{
    return WinState->XkbCtx;
}

static xkb_state*
WinGetXkbState()
{
    return WinState->XkbState;
}

static void
WinOpen()
{
    DASSERT(!WinState->Opened);
    WinApplyDeviceProfile();

    wayland* W = &WinState->Conn;
    wayland_buffer* Cmd = &WinState->WaylandCmd;
    WinState->Surface = WaylandNew(W, Wayland_Surface, nullptr);
    WAYLAND_PUSH(Cmd, WinState->Compositor, COMPOSITOR_CREATE_SURFACE, WIRE_UINT(WinState->Surface));

    WinState->XdgSurface = WaylandNew(W, Wayland_XdgSurface, nullptr);
    WAYLAND_PUSH(Cmd, WinState->WmBase, XDG_WM_BASE_GET_XDG_SURFACE, WIRE_UINT(WinState->XdgSurface),
                 WIRE_UINT(WinState->Surface));

    WinState->Toplevel = WaylandNew(W, Wayland_XdgToplevel, nullptr);
    WAYLAND_PUSH(Cmd, WinState->XdgSurface, XDG_SURFACE_GET_TOPLEVEL, WIRE_UINT(WinState->Toplevel));
    WAYLAND_PUSH(Cmd, WinState->Toplevel, XDG_TOPLEVEL_SET_TITLE, WIRE_STRING(WinState->Config.Title));
    WAYLAND_PUSH(Cmd, WinState->Toplevel, XDG_TOPLEVEL_SET_APP_ID, WIRE_STRING(WinState->Config.Title));

    if (WinState->Config.MaxSize)
        WAYLAND_PUSH(Cmd, WinState->Toplevel, XDG_TOPLEVEL_SET_MAX_SIZE, WIRE_INT((int32_t)WinState->Config.Width),
                     WIRE_INT((int32_t)WinState->Config.Height));

    if (WinState->Config.Fullscreen)
        WAYLAND_PUSH(Cmd, WinState->Toplevel, XDG_TOPLEVEL_SET_FULLSCREEN, WIRE_UINT(0));

    WAYLAND_PUSH(Cmd, WinState->Surface, SURFACE_COMMIT);
    WaylandSubmit(W, Cmd);

    while (!WinState->Configured && !WinState->Failed)
        WlDispatch(-1, nullptr);

    ASSERT_ALWAYS(!WinState->Failed, "wayland connection failed");
    WinState->Opened = true;
}

static void
WinShow()
{
}

static void
WinGetSize(uint32_t* Width, uint32_t* Height)
{
    *Width = WinState->Width;
    *Height = WinState->Height;
}

static void
WinSetTitle(byteview Title)
{
    DASSERT(WinState->Opened);

    char Text[1024];
    uint32_t Size = (uint32_t)MIN(Title.Size, sizeof(Text) - 1);
    memcpy(Text, Title.Data, Size);
    Text[Size] = 0;

    wayland_buffer* Cmd = &WinState->WaylandCmd;
    WAYLAND_PUSH(Cmd, WinState->Toplevel, XDG_TOPLEVEL_SET_TITLE, WIRE_STRING(Text));
    WaylandSubmit(&WinState->Conn, Cmd);
    WlFlush();
}

static void
WinSetCursor(window_cursor Cursor)
{
    if (WinState->Cursor == Cursor)
        return;

    WinState->Cursor = Cursor;
    WlSendCursor();
    WlFlush();
}

static void
WinSetFullscreen(bool Fullscreen)
{
    wayland_buffer* Cmd = &WinState->WaylandCmd;
    if (Fullscreen)
        WAYLAND_PUSH(Cmd, WinState->Toplevel, XDG_TOPLEVEL_SET_FULLSCREEN, WIRE_UINT(0));
    else
        WAYLAND_PUSH(Cmd, WinState->Toplevel, XDG_TOPLEVEL_UNSET_FULLSCREEN);

    WaylandSubmit(&WinState->Conn, Cmd);
    WlFlush();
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

    wayland_buffer* Cmd = &WinState->WaylandCmd;
    WAYLAND_PUSH(Cmd, WinState->Toplevel, XDG_TOPLEVEL_SET_MAX_SIZE, WIRE_INT((int32_t)WinState->Config.Width),
                 WIRE_INT((int32_t)WinState->Config.Height));
    WAYLAND_PUSH(Cmd, WinState->Surface, SURFACE_COMMIT);
    WaylandSubmit(&WinState->Conn, Cmd);
    WlFlush();
    WlApplySize();
}

#define WAYLAND_DEFAULT_FRAME_INTERVAL_US (1'000'000ull / 60ull)

static uint64_t
WinGetFrameIntervalUs()
{
    wayland_output* Output = WlCurrentOutput();
    if (!Output || Output->Refresh <= 0)
        return WAYLAND_DEFAULT_FRAME_INTERVAL_US;

    return 1'000'000'000ull / (uint64_t)Output->Refresh;
}

static uint32_t
WinGetContentScale()
{
    wayland_output* Output = WlCurrentOutput();
    if (Output && Output->Scale > 1)
        return (uint32_t)Output->Scale * 100;

    if (!Output || Output->Width <= 0 || Output->MmWidth < 100)
        return 100;

    uint32_t Dpi = (uint32_t)(Output->Width * 254u / ((uint32_t)Output->MmWidth * 10u));

    return Dpi >= 168 && Output->Height >= 1200 ? 200 : Dpi >= 120 ? 150 : 100;
}

static uint32_t
WinGetSubpixelOrder()
{
    wayland_output* Output = WlCurrentOutput();
    if (!Output)
        return 0;

    if (Output->Subpixel == OUTPUT_SUBPIXEL_HORIZONTAL_RGB)
        return 1;

    if (Output->Subpixel == OUTPUT_SUBPIXEL_HORIZONTAL_BGR)
        return 2;

    return 0;
}

static void
WlRepeat()
{
    if (!WinState->RepeatKeycode || WinState->RepeatRate <= 0)
        return;

    uint64_t Now = GetMonoTimeMicros();
    if (Now < WinState->RepeatAt)
        return;

    uint64_t Interval = 1'000'000ull / (uint64_t)WinState->RepeatRate;
    WinState->RepeatAt = MAX(WinState->RepeatAt + Interval, Now + Interval / 2);
    WlKeyEvent(WinState->RepeatKeycode, true, true);
}

static bool
WinPollEvent(window_event* OutEvent)
{
    *OutEvent = window_event{};

    if (!WinState->EventsCount)
        WlDispatch(0, nullptr);

    if (!WinState->EventsCount)
        WlRepeat();

    if (!WinState->EventsCount)
        return false;

    uint32_t Index = WinState->EventsHead;
    WinState->EventsHead = (WinState->EventsHead + 1) % WAYLAND_EVENTS_CAPACITY;
    --WinState->EventsCount;

    *OutEvent = WinState->Events[Index];
    WlApplyMods(&WinState->EventMods[Index]);

    return true;
}

static uint64_t
WlWaitDeadline(uint64_t Deadline)
{
    if (WinState->RepeatKeycode && WinState->RepeatRate > 0)
        Deadline = MIN(Deadline, WinState->RepeatAt);

    wayland_clipboard* C = WinState->Clipboard;
    if (!C)
        return Deadline;

    if (C->PasteFd >= 0)
        Deadline = MIN(Deadline, C->PasteDeadline);

    for (uint32_t i = 0; i < WAYLAND_SENDS_CAPACITY; ++i) {
        if (C->Sends[i].Fd >= 0)
            Deadline = MIN(Deadline, C->Sends[i].Deadline);
    }

    return Deadline;
}

static uint32_t
WlGetPresentModifiers(uint64_t** Modifiers)
{
    *Modifiers = WinState->Modifiers;
    return WinState->Dmabuf ? WinState->ModifiersCount : 0;
}

static void
WlDestroyBuffer(uint32_t Slot)
{
    if (!WinState->Buffers[Slot])
        return;

    wayland_buffer* Cmd = &WinState->WaylandCmd;
    WAYLAND_PUSH(Cmd, WinState->Buffers[Slot], BUFFER_DESTROY);
    WaylandSubmit(&WinState->Conn, Cmd);
    WaylandDestroy(&WinState->Conn, WinState->Buffers[Slot]);
    WinState->Buffers[Slot] = 0;
    WinState->BuffersBusy[Slot] = false;
}

static void
WlCreateBuffer(uint32_t Slot, int Fd, uint32_t Offset, uint32_t Pitch, uint64_t Modifier, uint32_t Width,
               uint32_t Height)
{
    DASSERT(Slot < WAYLAND_PRESENT_BUFFERS && WinState->Dmabuf);
    WlDestroyBuffer(Slot);

    wayland* W = &WinState->Conn;
    wayland_buffer* Cmd = &WinState->WaylandCmd;
    uint32_t Params = WaylandNew(W, Wayland_DmabufParams, nullptr);
    WAYLAND_PUSH(Cmd, WinState->Dmabuf, DMABUF_CREATE_PARAMS, WIRE_UINT(Params));
    WAYLAND_PUSH(Cmd, Params, DMABUF_PARAMS_ADD, WIRE_FD(Fd), WIRE_UINT(0), WIRE_UINT(Offset), WIRE_UINT(Pitch),
                 WIRE_UINT((uint32_t)(Modifier >> 32)), WIRE_UINT((uint32_t)Modifier));

    WinState->Buffers[Slot] = WaylandNew(W, Wayland_Buffer, &WinState->BuffersBusy[Slot]);
    WAYLAND_PUSH(Cmd, Params, DMABUF_PARAMS_CREATE_IMMED, WIRE_UINT(WinState->Buffers[Slot]), WIRE_INT(Width),
                 WIRE_INT(Height), WIRE_UINT(DRM_FORMAT_XRGB8888), WIRE_UINT(0));
    WAYLAND_PUSH(Cmd, Params, DMABUF_PARAMS_DESTROY);
    WaylandDestroy(W, Params);
    WaylandSubmit(W, Cmd);
    WlFlush();
}

static void
WlWaitUntil(uint64_t Deadline)
{
    uint64_t Now = GetMonoTimeMicros();
    if (Now < Deadline)
        WlDispatch((int)((Deadline - Now + 999) / 1000), nullptr);
}

#define WAYLAND_FRAME_TIMEOUT_US 100000ull
#define WAYLAND_RELEASE_TIMEOUT_US 1000000ull

static uint32_t
WlAcquireBuffer(uint32_t Count)
{
    uint64_t Deadline = WinState->CommitAt + WAYLAND_FRAME_TIMEOUT_US;
    while (WinState->FrameCallback && !WinState->Failed && GetMonoTimeMicros() < Deadline)
        WlWaitUntil(Deadline);

    Deadline = GetMonoTimeMicros() + WAYLAND_RELEASE_TIMEOUT_US;
    while (!WinState->Failed) {
        for (uint32_t i = 1; i <= Count; ++i) {
            uint32_t Slot = (WinState->LastBuffer + i) % Count;
            if (WinState->Buffers[Slot] && !WinState->BuffersBusy[Slot])
                return Slot;
        }

        if (GetMonoTimeMicros() >= Deadline)
            break;

        WlWaitUntil(Deadline);
    }

    return UINT32_MAX;
}

static void
WlPresentBuffer(uint32_t Slot, uint32_t Width, uint32_t Height, uint64_t Frame)
{
    wayland* W = &WinState->Conn;
    wayland_buffer* Cmd = &WinState->WaylandCmd;
    WAYLAND_PUSH(Cmd, WinState->Surface, SURFACE_ATTACH, WIRE_UINT(WinState->Buffers[Slot]), WIRE_INT(0), WIRE_INT(0));
    WAYLAND_PUSH(Cmd, WinState->Surface, SURFACE_DAMAGE_BUFFER, WIRE_INT(0), WIRE_INT(0), WIRE_INT(Width),
                 WIRE_INT(Height));

    if (!WinState->FrameCallback) {
        WinState->FrameCallback = WaylandNew(W, Wayland_Callback, nullptr);
        WAYLAND_PUSH(Cmd, WinState->Surface, SURFACE_FRAME, WIRE_UINT(WinState->FrameCallback));
    }

    if (WinState->Presentation) {
        uint32_t Feedback = WaylandNew(W, Wayland_Feedback, (void*)(uintptr_t)Frame);
        WAYLAND_PUSH(Cmd, WinState->Presentation, PRESENTATION_FEEDBACK, WIRE_UINT(WinState->Surface),
                     WIRE_UINT(Feedback));
    }

    WAYLAND_PUSH(Cmd, WinState->Surface, SURFACE_COMMIT);
    WaylandSubmit(W, Cmd);
    WlFlush();

    WinState->BuffersBusy[Slot] = true;
    WinState->LastBuffer = Slot;
    WinState->CommitAt = GetMonoTimeMicros();
}

static void
WinWaitSource(uint64_t Now, uint64_t Deadline, window_wait_source* Source)
{
    pollfd Fd{Source ? (int)Source->Handle : -1,
              (short)(Source ? (Source->Read ? POLLIN : 0) | (Source->Write ? POLLOUT : 0) : 0), 0};

    if (!WinState->EventsCount)
        WlDispatch((int)WinWaitTimeoutMs(Now, WlWaitDeadline(Deadline)), &Fd);
}
