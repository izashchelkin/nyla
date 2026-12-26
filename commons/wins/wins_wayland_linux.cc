static float
WinGetPixelScale()
{
    return 1.0f;
}

#define WAYLAND_EVENTS_CAPACITY 256
#define WAYLAND_OUTPUTS_CAPACITY 8
#define WAYLAND_WHEEL_STEP 120
#define WAYLAND_SCROLL_STEP 15.0
#define WAYLAND_DEFAULT_FRAME_INTERVAL_US (1'000'000ull / 60ull)
#define WAYLAND_SENDS_CAPACITY 8
#define WAYLAND_TRANSFER_TIMEOUT_US 5000000ull
#define WAYLAND_SELECTIONS 2
#define WAYLAND_SEAT_VERSION 8u
#define WAYLAND_PRESENT_BUFFERS 3
#define WAYLAND_MODIFIERS_CAPACITY 64
#define WAYLAND_FRAME_TIMEOUT_US 100000ull
#define WAYLAND_RELEASE_TIMEOUT_US 1000000ull
#define DRM_FORMAT_XRGB8888 0x34325258u

struct wayland_output
{
    uint32_t Id;
    uint32_t Name;
    int32_t  MmWidth;
    int32_t  Subpixel;
    int32_t  Width;
    int32_t  Height;
    int32_t  Refresh;
    int32_t  Scale;
};

struct wayland_mods
{
    uint32_t Depressed;
    uint32_t Latched;
    uint32_t Locked;
    uint32_t Group;
};

static const char* WlTextMimes[] = {"text/plain;charset=utf-8", "UTF8_STRING", "text/plain"};

struct wayland_send
{
    int      Fd;
    uint32_t Selection;
    uint32_t Offset;
    uint64_t Deadline;
};

struct wayland_clipboard
{
    uint8_t      Bytes[WAYLAND_SELECTIONS][WINDOW_CLIPBOARD_CAPACITY];
    uint32_t     Size[WAYLAND_SELECTIONS];
    wayland_send Sends[WAYLAND_SENDS_CAPACITY];
    int          PasteFd;
    uint64_t     PasteDeadline;
};

struct wins_wayland
{
    wayland_buffer WaylandCmd;
    wayland        Conn;
    uint32_t       Registry;
    uint32_t       Compositor;
    uint32_t       WmBase;
    uint32_t       Seat;
    uint32_t       Keyboard;
    uint32_t       Pointer;
    uint32_t       Surface;
    uint32_t       XdgSurface;
    uint32_t       Toplevel;
    uint32_t       Dmabuf;
    uint32_t       Presentation;

    wayland_output Outputs[WAYLAND_OUTPUTS_CAPACITY];
    uint32_t       OutputsCount;
    uint32_t       Entered;

    uint32_t Width;
    uint32_t Height;
    uint32_t BufferScale;
    uint32_t LogicalWidth;
    uint32_t LogicalHeight;
    uint32_t PendingWidth;
    uint32_t PendingHeight;
    bool     PendingFullscreen;
    bool     PendingSuspended;
    bool     Configured;
    bool     Fullscreen;
    bool     Suspended;
    bool     Failed;

    xkb_context* XkbCtx;
    xkb_keymap*  XkbKeymap;
    xkb_state*   XkbState;
    wayland_mods Mods;
    uint32_t     KeyCodes[KEY_COUNT];
    bool         KeysDown[256];

    int32_t  RepeatRate;
    int32_t  RepeatDelay;
    uint32_t RepeatKeycode;
    uint64_t RepeatAt;

    int32_t  PointerX;
    int32_t  PointerY;
    uint32_t Buttons;
    uint32_t AxisSource;
    int32_t  Wheel;
    double   Scroll;

    window_event Events[WAYLAND_EVENTS_CAPACITY];
    wayland_mods EventMods[WAYLAND_EVENTS_CAPACITY];
    uint32_t     EventsHead;
    uint32_t     EventsCount;

    uint32_t           Serial;
    uint32_t           DataManager;
    uint32_t           DataDevice;
    uint32_t           PrimaryManager;
    uint32_t           PrimaryDevice;
    uint32_t           Introduced[WAYLAND_SELECTIONS];
    uint32_t           IntroducedMime[WAYLAND_SELECTIONS];
    uint32_t           Offers[WAYLAND_SELECTIONS];
    uint32_t           OfferMime[WAYLAND_SELECTIONS];
    uint32_t           Sources[WAYLAND_SELECTIONS];
    wayland_clipboard* Clipboard;

    uint64_t Modifiers[WAYLAND_MODIFIERS_CAPACITY];
    uint32_t ModifiersCount;
    uint32_t Buffers[WAYLAND_PRESENT_BUFFERS];
    bool     BuffersBusy[WAYLAND_PRESENT_BUFFERS];
    uint32_t LastBuffer;
    uint32_t FrameCallback;
    uint64_t FrameDoneAt;
    uint64_t CommitAt;
    uint32_t PresentClock;
    uint64_t DisplayedFrame;
    uint64_t DisplayedAt;
    uint64_t DisplayedRefreshNs;
};

static wins_wayland* Wl;

static void
WlApplyMods(wayland_mods* Mods)
{
    if (Wl->XkbState)
        xkb_state_update_mask(Wl->XkbState, Mods->Depressed, Mods->Latched, Mods->Locked, 0, 0, Mods->Group);
}

static bool
WlModActive(const char* Name)
{
    return xkb_state_mod_name_is_active(Wl->XkbState, Name, XKB_STATE_MODS_EFFECTIVE) > 0;
}

static uint32_t
WlModifiers()
{
    if (!Wl->XkbState)
        return 0;

    WlApplyMods(&Wl->Mods);

    return (WlModActive(XKB_MOD_NAME_SHIFT) ? WindowModifier_Shift : 0u) |
           (WlModActive(XKB_MOD_NAME_CTRL) ? WindowModifier_Ctrl : 0u) |
           (WlModActive(XKB_MOD_NAME_ALT) ? WindowModifier_Alt : 0u) |
           (WlModActive(XKB_MOD_NAME_LOGO) ? WindowModifier_Super : 0u) |
           (WlModActive(XKB_MOD_NAME_CAPS) ? WindowModifier_CapsLock : 0u);
}

static window_event*
WlPushEvent(window_event_type Type)
{
    if (Wl->EventsCount == WAYLAND_EVENTS_CAPACITY) {
        Wl->EventsHead = (Wl->EventsHead + 1) % WAYLAND_EVENTS_CAPACITY;
        --Wl->EventsCount;
    }

    uint32_t Index = (Wl->EventsHead + Wl->EventsCount++) % WAYLAND_EVENTS_CAPACITY;
    window_event* E = &Wl->Events[Index];
    *E = window_event{};
    E->Type = Type;
    E->Modifiers = WlModifiers();
    Wl->EventMods[Index] = Wl->Mods;

    return E;
}

static window_event*
WlPushMouse(window_event_type Type)
{
    window_event* E = WlPushEvent(Type);
    E->Mouse.x = Wl->PointerX * (int32_t)MAX(Wl->BufferScale, 1u);
    E->Mouse.y = Wl->PointerY * (int32_t)MAX(Wl->BufferScale, 1u);
    E->Mouse.Buttons = Wl->Buttons;

    return E;
}

static void
WlFail()
{
    if (Wl->Failed)
        return;

    Wl->Failed = true;
    WlPushEvent(WindowEvent_Quit);
}

static void
WlFlush()
{
    if (!WaylandFlush(&Wl->Conn))
        WlFail();
}

static wayland_output*
WlFindOutput(uint32_t Id)
{
    for (uint32_t i = 0; i < Wl->OutputsCount; ++i) {
        if (Wl->Outputs[i].Id == Id)
            return &Wl->Outputs[i];
    }

    return nullptr;
}

static wayland_output*
WlCurrentOutput()
{
    wayland_output* Output = Wl->Entered ? WlFindOutput(Wl->Entered) : nullptr;
    if (!Output && Wl->OutputsCount)
        Output = &Wl->Outputs[0];

    return Output;
}

static void
WlUpdateBufferScale()
{
    wayland_output* Output = WlCurrentOutput();
    uint32_t Scale = Output ? (uint32_t)MAX(Output->Scale, 1) : 1;
    if (!Wl->Surface || Scale == Wl->BufferScale)
        return;

    Wl->BufferScale = Scale;
    wayland_buffer* Cmd = &Wl->WaylandCmd;
    WAYLAND_PUSH(Cmd, Wl->Surface, SURFACE_SET_BUFFER_SCALE, WIRE_INT(Scale));
    WaylandSubmit(&Wl->Conn, Cmd);
    if (Wl->Configured) {
        Wl->Width = Wl->LogicalWidth * Scale;
        Wl->Height = Wl->LogicalHeight * Scale;
        WlPushEvent(WindowEvent_Resize);
    }
}

static void
WlRefreshKeyCodes()
{
    for (uint32_t i = 1; i < KEY_COUNT; ++i) {
        xkb_keycode_t Keycode = xkb_keymap_key_by_name(Wl->XkbKeymap, XkbKeyName((key)i));
        Wl->KeyCodes[i] = Keycode == XKB_KEYCODE_INVALID ? 0 : Keycode;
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

    xkb_keymap* Keymap = xkb_keymap_new_from_buffer(Wl->XkbCtx, Map, strnlen(Map, Size), XKB_KEYMAP_FORMAT_TEXT_V1,
                                                    XKB_KEYMAP_COMPILE_NO_FLAGS);
    munmap(Map, Size);
    if (!Keymap)
        return;

    xkb_state* State = xkb_state_new(Keymap);
    if (!State) {
        xkb_keymap_unref(Keymap);
        return;
    }

    if (Wl->XkbState)
        xkb_state_unref(Wl->XkbState);

    if (Wl->XkbKeymap)
        xkb_keymap_unref(Wl->XkbKeymap);

    Wl->XkbKeymap = Keymap;
    Wl->XkbState = State;
    WlRefreshKeyCodes();
}

static void
WlKeyEvent(uint32_t Keycode, bool Down, bool Repeat)
{
    window_event* E = WlPushEvent(Down ? WindowEvent_KeyDown : WindowEvent_KeyUp);
    E->Keycode = Keycode;
    E->Repeat = Repeat;

    for (uint32_t i = 1; i < KEY_COUNT; ++i) {
        if (Wl->KeyCodes[i] == Keycode)
            E->Key = (key)i;
    }

    if (Keycode < COUNT(Wl->KeysDown))
        Wl->KeysDown[Keycode] = Down;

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

    uint32_t OtherCode = Wl->KeyCodes[Other];
    bool OtherDown = Other != Key_Unknown && OtherCode < COUNT(Wl->KeysDown) && Wl->KeysDown[OtherCode];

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

    bool Repeats = Wl->XkbKeymap && xkb_keymap_key_repeats(Wl->XkbKeymap, Keycode);
    if (Down && Repeats && Wl->RepeatRate > 0) {
        Wl->RepeatKeycode = Keycode;
        Wl->RepeatAt = GetMonoTimeMicros() + (uint64_t)Wl->RepeatDelay * 1000;
    } else if (!Down && Keycode == Wl->RepeatKeycode) {
        Wl->RepeatKeycode = 0;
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
        Wl->Buttons |= 1u << Mapped;
    else
        Wl->Buttons &= ~(1u << Mapped);

    window_event* E = WlPushMouse(Down ? WindowEvent_MouseDown : WindowEvent_MouseUp);
    E->Mouse.Button = Mapped;
}

static void
WlPushWheel(int32_t Wheel)
{
    window_event* E = WlPushMouse(WindowEvent_MouseWheel);
    E->Mouse.Wheel = Wheel;
}

static void
WlAxis(uint32_t Axis, double Value)
{
    bool Continuous = Wl->AxisSource == POINTER_AXIS_SOURCE_FINGER || Wl->AxisSource == POINTER_AXIS_SOURCE_CONTINUOUS;
    if (Axis != POINTER_AXIS_VERTICAL || !Continuous)
        return;

    Wl->Scroll += Value;

    for (; Wl->Scroll >= WAYLAND_SCROLL_STEP; Wl->Scroll -= WAYLAND_SCROLL_STEP)
        WlPushWheel(-1);

    for (; Wl->Scroll <= -WAYLAND_SCROLL_STEP; Wl->Scroll += WAYLAND_SCROLL_STEP)
        WlPushWheel(1);
}

static void
WlAxisValue120(uint32_t Axis, int32_t Value)
{
    if (Axis != POINTER_AXIS_VERTICAL)
        return;

    Wl->Wheel += Value;

    for (; Wl->Wheel >= WAYLAND_WHEEL_STEP; Wl->Wheel -= WAYLAND_WHEEL_STEP)
        WlPushWheel(-1);

    for (; Wl->Wheel <= -WAYLAND_WHEEL_STEP; Wl->Wheel += WAYLAND_WHEEL_STEP)
        WlPushWheel(1);
}

static void
WlSeatCapabilities(uint32_t Capabilities)
{
    wayland_buffer* Cmd = &Wl->WaylandCmd;
    bool Keyboard = Capabilities & SEAT_CAPABILITY_KEYBOARD;
    if (Keyboard && !Wl->Keyboard) {
        Wl->Keyboard = WaylandNew(&Wl->Conn, Wayland_Keyboard, nullptr);
        WAYLAND_PUSH(Cmd, Wl->Seat, SEAT_GET_KEYBOARD, WIRE_UINT(Wl->Keyboard));
    } else if (!Keyboard && Wl->Keyboard) {
        WaylandDestroy(&Wl->Conn, Wl->Keyboard);
        Wl->Keyboard = 0;
        Wl->RepeatKeycode = 0;
    }

    bool Pointer = Capabilities & SEAT_CAPABILITY_POINTER;
    if (Pointer && !Wl->Pointer) {
        Wl->Pointer = WaylandNew(&Wl->Conn, Wayland_Pointer, nullptr);
        WAYLAND_PUSH(Cmd, Wl->Seat, SEAT_GET_POINTER, WIRE_UINT(Wl->Pointer));
    } else if (!Pointer && Wl->Pointer) {
        WaylandDestroy(&Wl->Conn, Wl->Pointer);
        Wl->Pointer = 0;
        Wl->Buttons = 0;
    }

    WaylandSubmit(&Wl->Conn, Cmd);
}

static void
WlDestroyOffer(uint32_t Selection, uint32_t Offer)
{
    if (!Offer)
        return;

    wayland_buffer* Cmd = &Wl->WaylandCmd;
    WAYLAND_PUSH(Cmd, Offer, Selection == WindowClipboard_Clipboard ? DATA_OFFER_DESTROY : PRIMARY_OFFER_DESTROY);
    WaylandSubmit(&Wl->Conn, Cmd);
    WaylandDestroy(&Wl->Conn, Offer);
}

static void
WlOfferMime(uint32_t Selection, uint32_t Offer, char* Mime)
{
    if (!Mime || Offer != Wl->Introduced[Selection])
        return;

    for (uint32_t i = 0; i < COUNT(WlTextMimes); ++i) {
        uint32_t Rank = i + 1;
        bool Better = !Wl->IntroducedMime[Selection] || Rank < Wl->IntroducedMime[Selection];
        if (Better && !strcmp(Mime, WlTextMimes[i]))
            Wl->IntroducedMime[Selection] = Rank;
    }
}

static void
WlIntroduceOffer(uint32_t Selection, uint32_t Offer)
{
    WlDestroyOffer(Selection, Wl->Introduced[Selection]);
    Wl->Introduced[Selection] = Offer;
    Wl->IntroducedMime[Selection] = 0;
    if (Offer)
        WaylandAdopt(&Wl->Conn, Offer, Selection == WindowClipboard_Clipboard ? Wayland_DataOffer : Wayland_PrimaryOffer,
                     nullptr);
}

static void
WlSelectOffer(uint32_t Selection, uint32_t Offer)
{
    if (Wl->Offers[Selection] != Offer)
        WlDestroyOffer(Selection, Wl->Offers[Selection]);

    Wl->Offers[Selection] = Offer;
    Wl->OfferMime[Selection] = 0;

    if (Offer && Offer == Wl->Introduced[Selection])
        Wl->OfferMime[Selection] = Wl->IntroducedMime[Selection];

    if (Offer == Wl->Introduced[Selection])
        Wl->Introduced[Selection] = 0;
}

static void
WlStopSend(wayland_send* Send)
{
    close(Send->Fd);
    Send->Fd = -1;
}

static void
WlStartSend(uint32_t Selection, char* Mime, int Fd)
{
    if (Fd < 0)
        return;

    wayland_clipboard* C = Wl->Clipboard;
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
    if (!Source || Source != Wl->Sources[Selection])
        return;

    wayland_buffer* Cmd = &Wl->WaylandCmd;
    WAYLAND_PUSH(Cmd, Source, Selection == WindowClipboard_Clipboard ? DATA_SOURCE_DESTROY : PRIMARY_SOURCE_DESTROY);
    WaylandSubmit(&Wl->Conn, Cmd);
    WaylandDestroy(&Wl->Conn, Source);
    Wl->Sources[Selection] = 0;
}

static void
WlInitDevices()
{
    if (!Wl->Seat)
        return;

    wayland_buffer* Cmd = &Wl->WaylandCmd;
    if (Wl->DataManager && !Wl->DataDevice) {
        Wl->DataDevice = WaylandNew(&Wl->Conn, Wayland_DataDevice, nullptr);
        WAYLAND_PUSH(Cmd, Wl->DataManager, DATA_DEVICE_MANAGER_GET_DATA_DEVICE, WIRE_UINT(Wl->DataDevice),
                     WIRE_UINT(Wl->Seat));
    }

    if (Wl->PrimaryManager && !Wl->PrimaryDevice) {
        Wl->PrimaryDevice = WaylandNew(&Wl->Conn, Wayland_PrimaryDevice, nullptr);
        WAYLAND_PUSH(Cmd, Wl->PrimaryManager, PRIMARY_MANAGER_GET_DEVICE, WIRE_UINT(Wl->PrimaryDevice),
                     WIRE_UINT(Wl->Seat));
    }

    WaylandSubmit(&Wl->Conn, Cmd);
}

static void
WlRegistryGlobal(uint32_t Name, char* Interface, uint32_t Version)
{
    if (!Interface)
        return;

    wayland* W = &Wl->Conn;
    wayland_buffer* Cmd = &Wl->WaylandCmd;
    uint32_t R = Wl->Registry;

    if (!strcmp(Interface, "wl_compositor")) {
        Wl->Compositor = WaylandBind(W, Cmd, R, Name, Interface, MIN(Version, 4u), Wayland_Compositor, nullptr);
    } else if (!strcmp(Interface, "xdg_wm_base")) {
        Wl->WmBase = WaylandBind(W, Cmd, R, Name, Interface, MIN(Version, 6u), Wayland_XdgWmBase, nullptr);
    } else if (!strcmp(Interface, "wl_seat") && !Wl->Seat) {
        Wl->Seat = WaylandBind(W, Cmd, R, Name, Interface, MIN(Version, WAYLAND_SEAT_VERSION), Wayland_Seat, nullptr);
    } else if (!strcmp(Interface, "wl_output") && Wl->OutputsCount < WAYLAND_OUTPUTS_CAPACITY) {
        wayland_output* Output = &Wl->Outputs[Wl->OutputsCount++];
        *Output = wayland_output{};
        Output->Name = Name;
        Output->Id = WaylandBind(W, Cmd, R, Name, Interface, MIN(Version, 2u), Wayland_Output, nullptr);
    } else if (!strcmp(Interface, "wl_data_device_manager")) {
        Wl->DataManager = WaylandBind(W, Cmd, R, Name, Interface, MIN(Version, 3u), Wayland_DataDeviceManager, nullptr);
    } else if (!strcmp(Interface, "zwp_primary_selection_device_manager_v1")) {
        Wl->PrimaryManager = WaylandBind(W, Cmd, R, Name, Interface, 1, Wayland_PrimaryManager, nullptr);
    } else if (!strcmp(Interface, "zwp_linux_dmabuf_v1") && Version >= 3) {
        Wl->Dmabuf = WaylandBind(W, Cmd, R, Name, Interface, 3, Wayland_Dmabuf, nullptr);
    } else if (!strcmp(Interface, "wp_presentation")) {
        Wl->Presentation = WaylandBind(W, Cmd, R, Name, Interface, 1, Wayland_Presentation, nullptr);
    }

    WaylandSubmit(W, Cmd);
}

static void
WlRegistryGlobalRemove(uint32_t Name)
{
    for (uint32_t i = 0; i < Wl->OutputsCount; ++i) {
        wayland_output* Output = &Wl->Outputs[i];
        if (Output->Name != Name)
            continue;

        if (Wl->Entered == Output->Id)
            Wl->Entered = 0;

        WaylandDestroy(&Wl->Conn, Output->Id);
        *Output = Wl->Outputs[--Wl->OutputsCount];
        break;
    }
}

static void
WlApplySize()
{
    Wl->LogicalWidth = Wl->PendingWidth ? Wl->PendingWidth : WinConfig.Width;
    Wl->LogicalHeight = Wl->PendingHeight ? Wl->PendingHeight : WinConfig.Height;

    if (WinConfig.MaxSize && !Wl->PendingFullscreen) {
        Wl->LogicalWidth = MIN(Wl->LogicalWidth, WinConfig.Width);
        Wl->LogicalHeight = MIN(Wl->LogicalHeight, WinConfig.Height);
    }

    uint32_t Width = Wl->LogicalWidth * MAX(Wl->BufferScale, 1u);
    uint32_t Height = Wl->LogicalHeight * MAX(Wl->BufferScale, 1u);
    bool Resized = Width != Wl->Width || Height != Wl->Height;

    Wl->Width = Width;
    Wl->Height = Height;
    Wl->Fullscreen = Wl->PendingFullscreen;

    if (Resized && Wl->Configured)
        WlPushEvent(WindowEvent_Resize);
}

static void
WlXdgSurfaceConfigure(uint32_t Serial)
{
    wayland_buffer* Cmd = &Wl->WaylandCmd;
    WAYLAND_PUSH(Cmd, Wl->XdgSurface, XDG_SURFACE_ACK_CONFIGURE, WIRE_UINT(Serial));
    WaylandSubmit(&Wl->Conn, Cmd);

    WlUpdateBufferScale();
    WlApplySize();
    Wl->Configured = true;

    if (Wl->Suspended == Wl->PendingSuspended)
        return;

    Wl->Suspended = Wl->PendingSuspended;
    WlPushEvent(WindowEvent_Visibility)->Visible = !Wl->Suspended;
}

static void
WlToplevelConfigure(wayland_message* M)
{
    int32_t Width = WaylandInt(M);
    int32_t Height = WaylandInt(M);
    Wl->PendingWidth = (uint32_t)MAX(Width, 0);
    Wl->PendingHeight = (uint32_t)MAX(Height, 0);
    Wl->PendingFullscreen = false;
    Wl->PendingSuspended = false;

    uint32_t Size = 0;
    uint32_t* States = (uint32_t*)WaylandArray(M, &Size);
    for (uint32_t i = 0; i < Size / 4; ++i) {
        if (States[i] == XDG_TOPLEVEL_STATE_FULLSCREEN)
            Wl->PendingFullscreen = true;

        if (States[i] == XDG_TOPLEVEL_STATE_SUSPENDED)
            Wl->PendingSuspended = true;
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
    if (clock_gettime((clockid_t)Wl->PresentClock, &Clock) == 0)
        Now = (uint64_t)Clock.tv_sec * 1'000'000'000ull + (uint64_t)Clock.tv_nsec;

    uint64_t MonoNow = GetMonoTimeMicros();
    uint64_t AgeUs = Now > At ? (Now - At) / 1000 : 0;
    Wl->DisplayedAt = At && Now && AgeUs < MonoNow ? MonoNow - AgeUs : 0;
    Wl->DisplayedFrame = (uint64_t)(uintptr_t)M->Data;
    Wl->DisplayedRefreshNs = RefreshNs;
}

static void
WlHandle(wayland_message* M)
{
    wayland* W = &Wl->Conn;

    switch (M->Kind) {
    case Wayland_Callback: {
        if (M->Object == Wl->FrameCallback) {
            Wl->FrameCallback = 0;
            Wl->FrameDoneAt = GetMonoTimeMicros();
        } else if (M->Data) {
            *(bool*)M->Data = true;
        }
    } break;

    case Wayland_Presentation: {
        if (M->Opcode == PRESENTATION_CLOCK_ID)
            Wl->PresentClock = WaylandUint(M);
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
            wayland_buffer* Cmd = &Wl->WaylandCmd;
            WAYLAND_PUSH(Cmd, Wl->WmBase, XDG_WM_BASE_PONG, WIRE_UINT(WaylandUint(M)));
            WaylandSubmit(&Wl->Conn, Cmd);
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
            Wl->Serial = WaylandUint(M);
            window_event* E = WlPushEvent(WindowEvent_Focus);
            E->Focused = true;
        } break;

        case KEYBOARD_LEAVE: {
            memset(Wl->KeysDown, 0, sizeof(Wl->KeysDown));
            Wl->RepeatKeycode = 0;
            window_event* E = WlPushEvent(WindowEvent_Focus);
            E->Focused = false;
        } break;

        case KEYBOARD_KEY: {
            Wl->Serial = WaylandUint(M);
            WaylandUint(M);
            uint32_t Key = WaylandUint(M);
            WlKey(Key, WaylandUint(M));
        } break;

        case KEYBOARD_MODIFIERS: {
            WaylandUint(M);
            Wl->Mods.Depressed = WaylandUint(M);
            Wl->Mods.Latched = WaylandUint(M);
            Wl->Mods.Locked = WaylandUint(M);
            Wl->Mods.Group = WaylandUint(M);
        } break;

        case KEYBOARD_REPEAT_INFO: {
            Wl->RepeatRate = WaylandInt(M);
            Wl->RepeatDelay = WaylandInt(M);
            if (Wl->RepeatRate <= 0)
                Wl->RepeatKeycode = 0;
        } break;

        default: {
        } break;
        }
    } break;

    case Wayland_Pointer: {
        switch (M->Opcode) {
        case POINTER_ENTER: {
            Wl->Serial = WaylandUint(M);
            WaylandUint(M);
            Wl->PointerX = (int32_t)WaylandFixed(M);
            Wl->PointerY = (int32_t)WaylandFixed(M);
            WlPushMouse(WindowEvent_MouseMove);
        } break;

        case POINTER_MOTION: {
            WaylandUint(M);
            Wl->PointerX = (int32_t)WaylandFixed(M);
            Wl->PointerY = (int32_t)WaylandFixed(M);
            WlPushMouse(WindowEvent_MouseMove);
        } break;

        case POINTER_BUTTON: {
            Wl->Serial = WaylandUint(M);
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
            Wl->AxisSource = UINT32_MAX;
        } break;

        case POINTER_AXIS_SOURCE: {
            Wl->AxisSource = WaylandUint(M);
        } break;

        case POINTER_AXIS_STOP: {
            WaylandUint(M);
            if (WaylandUint(M) == POINTER_AXIS_VERTICAL)
                Wl->Scroll = 0;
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
            Wl->Entered = WaylandUint(M);
            WlUpdateBufferScale();
        } else if (M->Opcode == SURFACE_LEAVE && WaylandUint(M) == Wl->Entered) {
            Wl->Entered = 0;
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
            if (Offer && Offer == Wl->Introduced[WindowClipboard_Clipboard])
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
        if (Format != DRM_FORMAT_XRGB8888 || Wl->ModifiersCount >= WAYLAND_MODIFIERS_CAPACITY)
            break;

        if (!Wl->ModifiersCount && Wl->Configured)
            WlPushEvent(WindowEvent_Resize);

        Wl->Modifiers[Wl->ModifiersCount++] = Modifier;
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
    Wl->Clipboard = PUSH_ALLOC(&PermanentAlloc, wayland_clipboard, 1);
    Wl->Clipboard->PasteFd = -1;

    for (uint32_t i = 0; i < WAYLAND_SENDS_CAPACITY; ++i)
        Wl->Clipboard->Sends[i].Fd = -1;
}

static bool
WinWriteClipboard(byteview Bytes, window_clipboard Selection)
{
    wayland_clipboard* C = Wl->Clipboard;
    bool Primary = Selection == WindowClipboard_Primary;
    if (Primary ? !Wl->PrimaryDevice : !Wl->DataDevice)
        return false;

    for (uint32_t i = 0; i < WAYLAND_SENDS_CAPACITY; ++i) {
        if (C->Sends[i].Fd >= 0 && C->Sends[i].Selection == (uint32_t)Selection)
            WlStopSend(&C->Sends[i]);
    }

    if (Bytes.Size)
        memcpy(C->Bytes[Selection], Bytes.Data, Bytes.Size);

    C->Size[Selection] = (uint32_t)Bytes.Size;

    uint32_t Old = Wl->Sources[Selection];
    uint32_t Source = 0;
    wayland_buffer* Cmd = &Wl->WaylandCmd;

    if (Primary) {
        Source = WaylandNew(&Wl->Conn, Wayland_PrimarySource, nullptr);
        WAYLAND_PUSH(Cmd, Wl->PrimaryManager, PRIMARY_MANAGER_CREATE_SOURCE, WIRE_UINT(Source));

        for (uint32_t i = 0; i < COUNT(WlTextMimes); ++i)
            WAYLAND_PUSH(Cmd, Source, PRIMARY_SOURCE_OFFER, WIRE_STRING(WlTextMimes[i]));

        WAYLAND_PUSH(Cmd, Wl->PrimaryDevice, PRIMARY_DEVICE_SET_SELECTION, WIRE_UINT(Source), WIRE_UINT(Wl->Serial));
    } else {
        Source = WaylandNew(&Wl->Conn, Wayland_DataSource, nullptr);
        WAYLAND_PUSH(Cmd, Wl->DataManager, DATA_DEVICE_MANAGER_CREATE_DATA_SOURCE, WIRE_UINT(Source));

        for (uint32_t i = 0; i < COUNT(WlTextMimes); ++i)
            WAYLAND_PUSH(Cmd, Source, DATA_SOURCE_OFFER, WIRE_STRING(WlTextMimes[i]));

        WAYLAND_PUSH(Cmd, Wl->DataDevice, DATA_DEVICE_SET_SELECTION, WIRE_UINT(Source), WIRE_UINT(Wl->Serial));
    }

    WaylandSubmit(&Wl->Conn, Cmd);
    WlCancelSource(Selection, Old);
    Wl->Sources[Selection] = Source;
    WlFlush();

    return true;
}

static bool
WinReadNativeClipboard(window_clipboard Selection)
{
    wayland_clipboard* C = Wl->Clipboard;
    uint32_t Offer = Wl->Offers[Selection];
    uint32_t Mime = Wl->OfferMime[Selection];

    if (Wl->Sources[Selection]) {
        memcpy(WinClipboardData->Bytes, C->Bytes[Selection], C->Size[Selection]);
        WinClipboardData->Size = C->Size[Selection];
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
    wayland_buffer* Cmd = &Wl->WaylandCmd;
    WAYLAND_PUSH(Cmd, Offer, Receive, WIRE_STRING(WlTextMimes[Mime - 1]), WIRE_FD(Pipe[1]));
    WaylandSubmit(&Wl->Conn, Cmd);
    WlFlush();
    close(Pipe[1]);

    C->PasteFd = Pipe[0];
    C->PasteDeadline = GetMonoTimeMicros() + WAYLAND_TRANSFER_TIMEOUT_US;

    return true;
}

static void
WlFinishPaste(bool Success)
{
    close(Wl->Clipboard->PasteFd);
    Wl->Clipboard->PasteFd = -1;
    WinFinishClipboard(Success);
}

static void
WlProgressPaste()
{
    wayland_clipboard* C = Wl->Clipboard;
    if (C->PasteFd < 0)
        return;

    for (;;) {
        uint8_t Extra;
        uint32_t Room = WINDOW_CLIPBOARD_CAPACITY - WinClipboardData->Size;
        uint8_t* At = Room ? WinClipboardData->Bytes + WinClipboardData->Size : &Extra;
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

        WinClipboardData->Size += (uint32_t)Size;
    }

    if (GetMonoTimeMicros() >= C->PasteDeadline)
        WlFinishPaste(false);
}

static void
WlProgressSends()
{
    wayland_clipboard* C = Wl->Clipboard;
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
    if (!Wl->Clipboard)
        return;

    WlProgressPaste();
    WlProgressSends();
}

static void
WlProcess()
{
    wayland_message M;
    while (WaylandNext(&Wl->Conn, &M))
        WlHandle(&M);

    if (Wl->Conn.Failed)
        WlFail();
}

static void
WlDispatch(int Timeout, pollfd* Source)
{
    if (Wl->Failed)
        return;

    WlProcess();
    WlFlush();

    pollfd Fds[3 + WAYLAND_SENDS_CAPACITY]{};
    Fds[0] = pollfd{Wl->Conn.Fd, POLLIN, 0};
    Fds[1] = Source ? *Source : pollfd{-1, 0, 0};
    Fds[2] = pollfd{Wl->Clipboard ? Wl->Clipboard->PasteFd : -1, POLLIN, 0};

    for (uint32_t i = 0; i < WAYLAND_SENDS_CAPACITY; ++i)
        Fds[3 + i] = pollfd{Wl->Clipboard ? Wl->Clipboard->Sends[i].Fd : -1, POLLOUT, 0};

    poll(Fds, COUNT(Fds), Timeout);

    if (Fds[0].revents & (POLLIN | POLLERR | POLLHUP))
        WaylandRead(&Wl->Conn);

    WlProcess();
    WinProgressClipboard();
}

static void
WlRoundtrip()
{
    bool Done = false;
    uint32_t Callback = WaylandNew(&Wl->Conn, Wayland_Callback, &Done);
    wayland_buffer* Cmd = &Wl->WaylandCmd;
    WAYLAND_PUSH(Cmd, 1, DISPLAY_SYNC, WIRE_UINT(Callback));
    WaylandSubmit(&Wl->Conn, Cmd);

    while (!Done && !Wl->Failed)
        WlDispatch(-1, nullptr);

    ASSERT_ALWAYS(!Wl->Failed, "wayland connection failed");
}

static void
Init1()
{
    Wl = PUSH_ALLOC(&PermanentAlloc, wins_wayland, 1);
    ASSERT_ALWAYS(WaylandConnect(&Wl->Conn, nullptr), "could not connect to wayland compositor");
    Wl->AxisSource = UINT32_MAX;
    Wl->PresentClock = CLOCK_MONOTONIC;

    Wl->XkbCtx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    ASSERT_ALWAYS(Wl->XkbCtx);

    Wl->Registry = WaylandNew(&Wl->Conn, Wayland_Registry, nullptr);
    wayland_buffer* Cmd = &Wl->WaylandCmd;
    WAYLAND_PUSH(Cmd, 1, DISPLAY_GET_REGISTRY, WIRE_UINT(Wl->Registry));
    WaylandSubmit(&Wl->Conn, Cmd);

    WlRoundtrip();
    ASSERT_ALWAYS(Wl->Compositor && Wl->WmBase, "wayland compositor lacks wl_compositor or xdg_wm_base");
    WlInitDevices();
    WlRoundtrip();
}

static xkb_context*
WinGetXkbContext()
{
    return Wl->XkbCtx;
}

static xkb_state*
WinGetXkbState()
{
    return Wl->XkbState;
}

static void
WinOpen()
{
    DASSERT(!WinOpened);
    WinApplyDeviceProfile();

    wayland* W = &Wl->Conn;
    wayland_buffer* Cmd = &Wl->WaylandCmd;
    Wl->Surface = WaylandNew(W, Wayland_Surface, nullptr);
    WAYLAND_PUSH(Cmd, Wl->Compositor, COMPOSITOR_CREATE_SURFACE, WIRE_UINT(Wl->Surface));

    Wl->XdgSurface = WaylandNew(W, Wayland_XdgSurface, nullptr);
    WAYLAND_PUSH(Cmd, Wl->WmBase, XDG_WM_BASE_GET_XDG_SURFACE, WIRE_UINT(Wl->XdgSurface),
                 WIRE_UINT(Wl->Surface));

    Wl->Toplevel = WaylandNew(W, Wayland_XdgToplevel, nullptr);
    WAYLAND_PUSH(Cmd, Wl->XdgSurface, XDG_SURFACE_GET_TOPLEVEL, WIRE_UINT(Wl->Toplevel));
    WAYLAND_PUSH(Cmd, Wl->Toplevel, XDG_TOPLEVEL_SET_TITLE, WIRE_STRING(WinConfig.Title));
    WAYLAND_PUSH(Cmd, Wl->Toplevel, XDG_TOPLEVEL_SET_APP_ID, WIRE_STRING(WinConfig.Title));

    if (WinConfig.MaxSize)
        WAYLAND_PUSH(Cmd, Wl->Toplevel, XDG_TOPLEVEL_SET_MAX_SIZE, WIRE_INT((int32_t)WinConfig.Width),
                     WIRE_INT((int32_t)WinConfig.Height));

    if (WinConfig.Fullscreen)
        WAYLAND_PUSH(Cmd, Wl->Toplevel, XDG_TOPLEVEL_SET_FULLSCREEN, WIRE_UINT(0));

    WAYLAND_PUSH(Cmd, Wl->Surface, SURFACE_COMMIT);
    WaylandSubmit(W, Cmd);

    while (!Wl->Configured && !Wl->Failed)
        WlDispatch(-1, nullptr);

    ASSERT_ALWAYS(!Wl->Failed, "wayland connection failed");
    WinOpened = true;
}

static void
WinShow()
{
}

static void
WinGetSize(uint32_t* Width, uint32_t* Height)
{
    *Width = Wl->Width;
    *Height = Wl->Height;
}

static void
WinSetTitle(byteview Title)
{
    DASSERT(WinOpened);

    char Text[1024];
    uint32_t Size = (uint32_t)MIN(Title.Size, sizeof(Text) - 1);
    memcpy(Text, Title.Data, Size);
    Text[Size] = 0;

    wayland_buffer* Cmd = &Wl->WaylandCmd;
    WAYLAND_PUSH(Cmd, Wl->Toplevel, XDG_TOPLEVEL_SET_TITLE, WIRE_STRING(Text));
    WaylandSubmit(&Wl->Conn, Cmd);
    WlFlush();
}

static void
WinSetFullscreen(bool Fullscreen)
{
    wayland_buffer* Cmd = &Wl->WaylandCmd;
    if (Fullscreen)
        WAYLAND_PUSH(Cmd, Wl->Toplevel, XDG_TOPLEVEL_SET_FULLSCREEN, WIRE_UINT(0));
    else
        WAYLAND_PUSH(Cmd, Wl->Toplevel, XDG_TOPLEVEL_UNSET_FULLSCREEN);

    WaylandSubmit(&Wl->Conn, Cmd);
    WlFlush();
}

static void
WinToggleFullscreen()
{
    WinSetFullscreen(!Wl->Fullscreen);
}

static void
WinSetMaxSize(uint32_t Width, uint32_t Height)
{
    DASSERT(WinOpened);

    WinConfig.Width = Width;
    WinConfig.Height = Height;
    WinConfig.MaxSize = true;
    WinApplyDeviceProfile();

    wayland_buffer* Cmd = &Wl->WaylandCmd;
    WAYLAND_PUSH(Cmd, Wl->Toplevel, XDG_TOPLEVEL_SET_MAX_SIZE, WIRE_INT((int32_t)WinConfig.Width),
                 WIRE_INT((int32_t)WinConfig.Height));
    WAYLAND_PUSH(Cmd, Wl->Surface, SURFACE_COMMIT);
    WaylandSubmit(&Wl->Conn, Cmd);
    WlFlush();
    WlApplySize();
}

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
    if (!Wl->RepeatKeycode || Wl->RepeatRate <= 0)
        return;

    uint64_t Now = GetMonoTimeMicros();
    if (Now < Wl->RepeatAt)
        return;

    uint64_t Interval = 1'000'000ull / (uint64_t)Wl->RepeatRate;
    Wl->RepeatAt = MAX(Wl->RepeatAt + Interval, Now + Interval / 2);
    WlKeyEvent(Wl->RepeatKeycode, true, true);
}

static bool
WinPollEvent(window_event* OutEvent)
{
    *OutEvent = window_event{};

    if (!Wl->EventsCount)
        WlDispatch(0, nullptr);

    if (!Wl->EventsCount)
        WlRepeat();

    if (!Wl->EventsCount)
        return false;

    uint32_t Index = Wl->EventsHead;
    Wl->EventsHead = (Wl->EventsHead + 1) % WAYLAND_EVENTS_CAPACITY;
    --Wl->EventsCount;

    *OutEvent = Wl->Events[Index];
    WlApplyMods(&Wl->EventMods[Index]);

    return true;
}

static uint64_t
WlWaitDeadline(uint64_t Deadline)
{
    if (Wl->RepeatKeycode && Wl->RepeatRate > 0)
        Deadline = MIN(Deadline, Wl->RepeatAt);

    wayland_clipboard* C = Wl->Clipboard;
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
    *Modifiers = Wl->Modifiers;
    return Wl->Dmabuf ? Wl->ModifiersCount : 0;
}

static void
WlDestroyBuffer(uint32_t Slot)
{
    if (!Wl->Buffers[Slot])
        return;

    wayland_buffer* Cmd = &Wl->WaylandCmd;
    WAYLAND_PUSH(Cmd, Wl->Buffers[Slot], BUFFER_DESTROY);
    WaylandSubmit(&Wl->Conn, Cmd);
    WaylandDestroy(&Wl->Conn, Wl->Buffers[Slot]);
    Wl->Buffers[Slot] = 0;
    Wl->BuffersBusy[Slot] = false;
}

static void
WlCreateBuffer(uint32_t Slot, int Fd, uint32_t Offset, uint32_t Pitch, uint64_t Modifier, uint32_t Width,
               uint32_t Height)
{
    DASSERT(Slot < WAYLAND_PRESENT_BUFFERS && Wl->Dmabuf);
    WlDestroyBuffer(Slot);

    wayland* W = &Wl->Conn;
    wayland_buffer* Cmd = &Wl->WaylandCmd;
    uint32_t Params = WaylandNew(W, Wayland_DmabufParams, nullptr);
    WAYLAND_PUSH(Cmd, Wl->Dmabuf, DMABUF_CREATE_PARAMS, WIRE_UINT(Params));
    WAYLAND_PUSH(Cmd, Params, DMABUF_PARAMS_ADD, WIRE_FD(Fd), WIRE_UINT(0), WIRE_UINT(Offset), WIRE_UINT(Pitch),
                 WIRE_UINT((uint32_t)(Modifier >> 32)), WIRE_UINT((uint32_t)Modifier));

    Wl->Buffers[Slot] = WaylandNew(W, Wayland_Buffer, &Wl->BuffersBusy[Slot]);
    WAYLAND_PUSH(Cmd, Params, DMABUF_PARAMS_CREATE_IMMED, WIRE_UINT(Wl->Buffers[Slot]), WIRE_INT(Width),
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

static uint32_t
WlAcquireBuffer(uint32_t Count)
{
    uint64_t Deadline = Wl->CommitAt + WAYLAND_FRAME_TIMEOUT_US;
    while (Wl->FrameCallback && !Wl->Failed && GetMonoTimeMicros() < Deadline)
        WlWaitUntil(Deadline);

    Deadline = GetMonoTimeMicros() + WAYLAND_RELEASE_TIMEOUT_US;
    while (!Wl->Failed) {
        for (uint32_t i = 1; i <= Count; ++i) {
            uint32_t Slot = (Wl->LastBuffer + i) % Count;
            if (Wl->Buffers[Slot] && !Wl->BuffersBusy[Slot])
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
    wayland* W = &Wl->Conn;
    wayland_buffer* Cmd = &Wl->WaylandCmd;
    WAYLAND_PUSH(Cmd, Wl->Surface, SURFACE_ATTACH, WIRE_UINT(Wl->Buffers[Slot]), WIRE_INT(0), WIRE_INT(0));
    WAYLAND_PUSH(Cmd, Wl->Surface, SURFACE_DAMAGE_BUFFER, WIRE_INT(0), WIRE_INT(0), WIRE_INT(Width),
                 WIRE_INT(Height));

    if (!Wl->FrameCallback) {
        Wl->FrameCallback = WaylandNew(W, Wayland_Callback, nullptr);
        WAYLAND_PUSH(Cmd, Wl->Surface, SURFACE_FRAME, WIRE_UINT(Wl->FrameCallback));
    }

    if (Wl->Presentation) {
        uint32_t Feedback = WaylandNew(W, Wayland_Feedback, (void*)(uintptr_t)Frame);
        WAYLAND_PUSH(Cmd, Wl->Presentation, PRESENTATION_FEEDBACK, WIRE_UINT(Wl->Surface), WIRE_UINT(Feedback));
    }

    WAYLAND_PUSH(Cmd, Wl->Surface, SURFACE_COMMIT);
    WaylandSubmit(W, Cmd);
    WlFlush();

    Wl->BuffersBusy[Slot] = true;
    Wl->LastBuffer = Slot;
    Wl->CommitAt = GetMonoTimeMicros();
}

static void
WinWaitSource(uint64_t Now, uint64_t Deadline, window_wait_source* Source)
{
    pollfd Fd{Source ? (int)Source->Handle : -1,
              (short)(Source ? (Source->Read ? POLLIN : 0) | (Source->Write ? POLLOUT : 0) : 0), 0};

    if (!Wl->EventsCount)
        WlDispatch((int)WinWaitTimeoutMs(Now, WlWaitDeadline(Deadline)), &Fd);
}
