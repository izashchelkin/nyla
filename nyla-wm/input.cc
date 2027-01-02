static binding Bindings[] = {
    {KEY_LEFT, BindingMod_Super | BindingMod_Ctrl, Command_Action, Action_MoveStack, -1, true, ""},
    {KEY_RIGHT, BindingMod_Super | BindingMod_Ctrl, Command_Action, Action_MoveStack, 1, true, ""},
    {KEY_E, BindingMod_Super, Command_Action, Action_MoveStack, -1, true, ""},
    {KEY_R, BindingMod_Super, Command_Action, Action_MoveStack, 1, true, ""},
    {KEY_ESC, BindingMod_Super, Command_Action, Action_ActivatePrevious, 0, false, ""},
    {KEY_TAB, BindingMod_Alt | BindingMod_Shift, Command_Action, Action_MoveLocal, -1, true, ""},
    {KEY_TAB, BindingMod_Alt, Command_Action, Action_MoveLocal, 1, true, ""},
    {KEY_D, BindingMod_Super, Command_Action, Action_MoveLocalUnzoom, -1, true, ""},
    {KEY_F, BindingMod_Super, Command_Action, Action_MoveLocalUnzoom, 1, true, ""},
    {KEY_G, BindingMod_Super, Command_Action, Action_ToggleZoom, 0, false, ""},
    {KEY_V, BindingMod_Super, Command_Action, Action_ToggleFollow, 0, false, ""},
    {KEY_Q, BindingMod_Super, Command_Action, Action_ToggleOverview, 0, false, ""},
    {KEY_LEFT, BindingMod_Super, Command_Action, Action_Resize, -1, true, ""},
    {KEY_RIGHT, BindingMod_Super, Command_Action, Action_Resize, 1, true, ""},
    {KEY_BACKSPACE, BindingMod_Super, Command_Action, Action_ToggleCenterScroll, 0, false, ""},
    {KEY_C, BindingMod_Super, Command_Action, Action_Relayout, 0, false, ""},
    {KEY_A, BindingMod_Super, Command_ToggleKeyboardLayout, Action_None, 0, false, ""},
    {KEY_F4, BindingMod_Alt, Command_Close, Action_None, 0, false, ""},
    {KEY_T, BindingMod_Super, Command_Spawn, Action_None, 0, false, "nyla-term"},
    {KEY_M, BindingMod_Super, Command_Action, Action_ToggleMirror, 0, false, ""},
    {KEY_S, BindingMod_Super, Command_ToggleMenu, Action_None, 0, false, ""},
    {KEY_BACKSPACE, BindingMod_Ctrl | BindingMod_Alt, Command_Quit, Action_None, 0, false, ""},
};

static void
KeyboardEnter(connection* Connection, uint32_t ObjectId, surface_window* Window)
{
    wayland_buffer* Cmd = &App->WaylandCmd;
    uint32_t Serial = NextSerial();
    WAYLAND_PUSH(Cmd, ObjectId, KEYBOARD_ENTER, WIRE_UINT(Serial), WIRE_UINT(Window->Id),
                 WIRE_ARRAY(App->Keyboard.Pressed, App->Keyboard.PressedCount * sizeof(App->Keyboard.Pressed[0])));
    WAYLAND_PUSH(Cmd, ObjectId, KEYBOARD_MODIFIERS, WIRE_UINT(Serial), WIRE_UINT(App->Keyboard.Depressed),
                 WIRE_UINT(App->Keyboard.Latched), WIRE_UINT(App->Keyboard.Locked), WIRE_UINT(App->Keyboard.Group));
    WaylandSubmit(Connection, Cmd);
}

static void
KeyboardUpdateModifiers()
{
    uint32_t Depressed = xkb_state_serialize_mods(App->Keyboard.State, XKB_STATE_MODS_DEPRESSED);
    uint32_t Latched = xkb_state_serialize_mods(App->Keyboard.State, XKB_STATE_MODS_LATCHED);
    uint32_t Locked = xkb_state_serialize_mods(App->Keyboard.State, XKB_STATE_MODS_LOCKED);
    uint32_t Group = xkb_state_serialize_layout(App->Keyboard.State, XKB_STATE_LAYOUT_EFFECTIVE);

    if (Depressed == App->Keyboard.Depressed && Latched == App->Keyboard.Latched && Locked == App->Keyboard.Locked &&
        Group == App->Keyboard.Group)
        return;

    if (Group != App->Keyboard.Group)
        App->RenderDirty = true;

    App->Keyboard.Depressed = Depressed;
    App->Keyboard.Latched = Latched;
    App->Keyboard.Locked = Locked;
    App->Keyboard.Group = Group;

    surface_window* Focus = WindowFromHandle(App->Keyboard.Focus);
    if (!Focus)
        return;

    connection* Connection = Focus->Connection;
    uint32_t Serial = NextSerial();
    wayland_buffer* Cmd = &App->WaylandCmd;
    for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(Connection, Object_Keyboard, ObjectId));) {
        WAYLAND_PUSH(Cmd, ObjectId, KEYBOARD_MODIFIERS, WIRE_UINT(Serial), WIRE_UINT(Depressed), WIRE_UINT(Latched),
                     WIRE_UINT(Locked), WIRE_UINT(Group));
        WaylandSubmit(Connection, Cmd);
    }
}

static client*
WindowClient(surface_window* Window)
{
    for (uint32_t i = 0; Window && i < MAX_WINDOWS; ++i) {
        if (Window->Client)
            return ClientFromId(Window->Client);

        Window = WindowParent(Window);
    }

    return nullptr;
}

static surface_window*
KeyboardTarget()
{
    if (App->InputSuspended || App->Menu.Open)
        return nullptr;

    if (App->Lock.Active) {
        surface_window* Lock = App->Lock.Window;

        return Lock && Lock->Mapped ? Lock : nullptr;
    }

    for (uint32_t i = App->WindowsCount; i > 0; --i) {
        surface_window* Window = &App->Windows[i - 1];
        if (Window->Handle && Window->PanelId && Window->Panel.Depth >= 2 && Window->Panel.Keyboard &&
            Window->Mapped)
            return Window;
    }

    client* Client = ActiveClient();
    if (!Client || !Client->Window || App->Overview.Open)
        return nullptr;

    popup* Grab = nullptr;

    for (uint32_t i = 0; i < MAX_POPUPS; ++i) {
        popup* Popup = &App->Popups[i];
        if (!Popup->Handle || !Popup->GrabOrder || !Popup->Window || (Grab && Grab->GrabOrder > Popup->GrabOrder))
            continue;

        client* Owner = WindowClient(Popup->Window);
        if (Owner && Owner->Window == Client->Window)
            Grab = Popup;
    }

    return Grab ? Grab->Window : Client->Window;
}

static uint32_t
SourceHandle(data_source* Source)
{
    return MakeHandle(Source->Generation, (uint32_t)(Source - App->Sources));
}

static data_source*
SourceFromHandle(uint32_t Handle)
{
    uint32_t Slot = HandleSlot(Handle);
    if (!Handle || Slot >= COUNT(App->Sources))
        return nullptr;

    data_source* Source = &App->Sources[Slot];
    if (!Source->Used || SourceHandle(Source) != Handle)
        return nullptr;

    return Source;
}

static void
OfferReceive(connection* Connection, uint32_t ObjectId, const char* Mime, int32_t Fd)
{
    uint32_t Handle = (uint32_t)(uintptr_t)WaylandData(Connection, ObjectId);
    data_source* Source = SourceFromHandle(Handle);
    bool Current = Source && App->Selections[Source->Kind].Source == Handle;
    uint32_t At = 0;

    while (Current && At < Source->MimesSize && strcmp(Source->Mimes + At, Mime))
        At += (uint32_t)strlen(Source->Mimes + At) + 1;

    if (!Current || At >= Source->MimesSize) {
        IoUringClose(Fd);
        return;
    }

    wayland_buffer* Cmd = &App->WaylandCmd;
    switch (Source->Protocol) {
    case SourceProtocol_Data: {
        WAYLAND_PUSH(Cmd, Source->Id, DATA_SOURCE_SEND, WIRE_STRING(Mime), WIRE_FD(Fd));
    } break;

    case SourceProtocol_Primary: {
        WAYLAND_PUSH(Cmd, Source->Id, PRIMARY_SOURCE_SEND, WIRE_STRING(Mime), WIRE_FD(Fd));
    } break;

    default: {
        WAYLAND_PUSH(Cmd, Source->Id, CONTROL_SOURCE_SEND, WIRE_STRING(Mime), WIRE_FD(Fd));
    } break;
    }

    WaylandSubmit(Source->Connection, Cmd);
    IoUringClose(Fd);
}

static void
SelectionSendOffer(connection* Connection, uint32_t Device, uint32_t Protocol, uint32_t Kind)
{
    uint32_t Version = WaylandVersion(Connection, Device);
    if (Protocol == SourceProtocol_Control && Kind == Selection_Primary &&
        Version < CONTROL_DEVICE_PRIMARY_SELECTION_SINCE)
        return;

    data_source* Source = SourceFromHandle(App->Selections[Kind].Source);
    uint32_t Offer = 0;
    wayland_buffer* Cmd = &App->WaylandCmd;
    if (Source) {
        uint32_t OfferKind = SelectionOfferKinds[Protocol];
        Offer = WaylandCreateServer(Connection, OfferKind, Version, (void*)(uintptr_t)SourceHandle(Source));
        if (!Offer)
            return;

        WAYLAND_PUSH(Cmd, Device, SelectionOfferEvents[Protocol], WIRE_UINT(Offer));
        WaylandSubmit(Connection, Cmd);

        for (uint32_t At = 0; At < Source->MimesSize; At += (uint32_t)strlen(Source->Mimes + At) + 1) {
            WAYLAND_PUSH(Cmd, Offer, SelectionMimeEvents[Protocol], WIRE_STRING(Source->Mimes + At));
            WaylandSubmit(Connection, Cmd);
        }
    }

    uint32_t Event = SelectionEvents[Protocol];
    if (Protocol == SourceProtocol_Control && Kind == Selection_Primary)
        Event = CONTROL_DEVICE_PRIMARY_SELECTION;

    WAYLAND_PUSH(Cmd, Device, Event, WIRE_UINT(Offer));
    WaylandSubmit(Connection, Cmd);
}

static void
KeyboardSetFocus(surface_window* Target)
{
    uint32_t Handle = Target ? Target->Handle : 0;
    if (Handle == App->Keyboard.Focus)
        return;

    surface_window* Old = WindowFromHandle(App->Keyboard.Focus);
    connection* OldConnection = Old ? Old->Connection : nullptr;
    if (Old) {
        uint32_t Serial = NextSerial();
        App->Keyboard.LeftConnection = OldConnection;
        App->Keyboard.LeftSerial = Serial;

        wayland_buffer* Cmd = &App->WaylandCmd;
        for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(OldConnection, Object_Keyboard, ObjectId));) {
            WAYLAND_PUSH(Cmd, ObjectId, KEYBOARD_LEAVE, WIRE_UINT(Serial), WIRE_UINT(Old->Id));
            WaylandSubmit(OldConnection, Cmd);
        }
    }

    App->Keyboard.Focus = 0;
    if (!Target)
        return;

    client* Client = WindowClient(Target);
    if (Client) {
        xkb_state_update_latched_locked(App->Keyboard.State, 0, 0, false, 0, 0, 0, true, (int32_t)Client->KeyboardGroup);
        KeyboardUpdateModifiers();
    }

    App->Keyboard.Focus = Handle;

    connection* Connection = Target->Connection;

    for (uint32_t Kind = 0; Kind < Selection_Count && Connection != OldConnection; ++Kind) {
        uint32_t Protocol = Kind == Selection_Clipboard ? SourceProtocol_Data : SourceProtocol_Primary;

        uint32_t DeviceKind = Kind == Selection_Clipboard ? Object_DataDevice : Object_PrimaryDevice;
        for (uint32_t Id = 0; (Id = WaylandNextOf(Connection, DeviceKind, Id));)
            SelectionSendOffer(Connection, Id, Protocol, Kind);
    }

    for (uint32_t Id = 0; (Id = WaylandNextOf(Connection, Object_Keyboard, Id));)
        KeyboardEnter(Connection, Id, Target);
}

static void
LayoutChanged(bool HoldScroll)
{
    App->Layout.HoldScroll = HoldScroll;
    App->LayoutDirty = true;
    KeyboardSetFocus(KeyboardTarget());
}

static void
ActivateClicked(client* Client)
{
    uint16_t Id = ClientId(Client);
    layout* Layout = &App->Layout;
    client_stack* Stack = LayoutActiveStack(Layout);
    if ((Stack->Flags & STACK_FLAG_ZOOM) || Layout->Follow || Stack->ActiveClient == Id || StackFind(Stack, Id) < 0)
        return;

    Stack->ActiveClient = Id;
    Layout->PreviousClient = 0;
    LayoutChanged(true);
}

static void
RunAction(uint32_t Action, int32_t Arg)
{
    layout* Layout = &App->Layout;

    switch (Action) {
    case Action_MoveStack: {
        LayoutMoveStack(Layout, App->Overview.Open ? OverviewStackDelta(Arg) : Arg);
    } break;

    case Action_MoveLocal: {
        LayoutMoveLocal(Layout, Arg, false);
    } break;

    case Action_MoveLocalUnzoom: {
        LayoutMoveLocal(Layout, Arg, true);
    } break;

    case Action_ActivatePrevious: {
        LayoutActivatePrevious(Layout);
    } break;

    case Action_ToggleZoom: {
        LayoutToggleZoom(Layout);
    } break;

    case Action_ToggleFollow: {
        LayoutToggleFollow(Layout);
    } break;

    case Action_Resize: {
        LayoutResizeActive(Layout, Arg);
    } break;

    case Action_ToggleCenterScroll: {
        LayoutToggleCenterScroll(Layout);
    } break;

    case Action_ToggleOverview: {
        App->Overview.Open = !App->Overview.Open;
        App->Pointer.Dirty = true;
    } break;

    case Action_ToggleMirror: {
        App->Kms.ToggleMirror = true;
    } break;

    default: {
    } break;
    }

    LayoutChanged(false);
}

static void
PointerWriteCursor(uint32_t Cursor, uint32_t Picture, int32_t HotspotX, int32_t HotspotY, bool Hidden)
{
    if (App->Pointer.CursorWindow == Cursor && App->Pointer.CursorPicture == Picture && App->Pointer.HotspotX == HotspotX &&
        App->Pointer.HotspotY == HotspotY && App->Pointer.CursorHidden == Hidden)
        return;

    App->RenderDirty = true;
    App->Pointer.CursorWindow  = Cursor;
    App->Pointer.CursorPicture = Picture;
    App->Pointer.HotspotX      = HotspotX;
    App->Pointer.HotspotY      = HotspotY;
    App->Pointer.CursorHidden  = Hidden;
}

static void
PointerFrame(connection* Connection, wayland_buffer* Cmd, uint32_t ObjectId)
{
    if (WaylandVersion(Connection, ObjectId) >= POINTER_FRAME_SINCE)
        WAYLAND_PUSH(Cmd, ObjectId, POINTER_FRAME);
}

static void
PointerRefresh(bool Moved)
{
    App->Pointer.Dirty = false;

    surface_window* Current = WindowFromHandle(App->Pointer.Focus);
    bool Held = !App->InputSuspended && App->Pointer.ButtonsDown && Current &&
                (!App->Lock.Active || WindowInLock(Current)) && !OverviewCovers(Current);

    uint32_t Count = App->InputSuspended ? 0 : App->HitsCount;
    window_hit* Hit = nullptr;

    for (uint32_t i = Count; i-- > 0 && !Hit;) {
        window_hit* Entry = &App->Hits[i];
        if (Held) {
            if (Entry->Window == App->Pointer.Focus)
                Hit = Entry;

            continue;
        }

        rect Visible = Entry->Visible;
        if (App->Pointer.X < Visible.X || App->Pointer.Y < Visible.Y || App->Pointer.X >= (double)Visible.X + Visible.Width ||
            App->Pointer.Y >= (double)Visible.Y + Visible.Height)
            continue;

        surface_window* Window = WindowFromHandle(Entry->Window);
        if (!Window || (App->Lock.Active && !WindowInLock(Window)) || OverviewCovers(Window))
            continue;

        if (WindowAcceptsInput(Window, App->Pointer.X - Entry->X, App->Pointer.Y - Entry->Y))
            Hit = Entry;
    }

    surface_window* Target = Held ? Current : Hit ? WindowFromHandle(Hit->Window) : nullptr;
    int32_t OriginX = Hit ? Hit->X : Held ? App->Pointer.OriginX : 0;
    int32_t OriginY = Hit ? Hit->Y : Held ? App->Pointer.OriginY : 0;
    double LocalX = App->Pointer.X - OriginX;
    double LocalY = App->Pointer.Y - OriginY;

    if (Target && Target == Current) {
        bool Shifted = OriginX != App->Pointer.OriginX || OriginY != App->Pointer.OriginY;
        App->Pointer.OriginX = OriginX;
        App->Pointer.OriginY = OriginY;
        if (!Moved && !Shifted)
            return;

        connection* Connection = Target->Connection;
        wayland_buffer* Cmd = &App->WaylandCmd;
        for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(Connection, Object_Pointer, ObjectId));) {
            WAYLAND_PUSH(Cmd, ObjectId, POINTER_MOTION, WIRE_UINT(App->Pointer.Time), WIRE_FIXED(LocalX),
                         WIRE_FIXED(LocalY));
            PointerFrame(Connection, Cmd, ObjectId);
            WaylandSubmit(Connection, Cmd);
        }

        return;
    }

    if (Current) {
        uint32_t Serial = NextSerial();

        connection* Connection = Current->Connection;
        wayland_buffer* Cmd = &App->WaylandCmd;
        for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(Connection, Object_Pointer, ObjectId));) {
            WAYLAND_PUSH(Cmd, ObjectId, POINTER_LEAVE, WIRE_UINT(Serial), WIRE_UINT(Current->Id));
            PointerFrame(Connection, Cmd, ObjectId);
            WaylandSubmit(Connection, Cmd);
        }
    }

    App->Pointer.Focus = Target ? Target->Handle : 0;
    App->Pointer.OriginX = OriginX;
    App->Pointer.OriginY = OriginY;
    PointerWriteCursor(0, CursorPicture_Arrow, 0, 0, false);

    if (!Target)
        return;

    uint32_t Serial = NextSerial();

    connection* Connection = Target->Connection;
    wayland_buffer* Cmd = &App->WaylandCmd;
    for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(Connection, Object_Pointer, ObjectId));) {
        WAYLAND_PUSH(Cmd, ObjectId, POINTER_ENTER, WIRE_UINT(Serial), WIRE_UINT(Target->Id), WIRE_FIXED(LocalX),
                     WIRE_FIXED(LocalY));
        PointerFrame(Connection, Cmd, ObjectId);
        WaylandSubmit(Connection, Cmd);
    }
}

static void
PointerMoveTo(double X, double Y, uint32_t Time)
{
    App->Pointer.X = CLAMP(X, 0.0, (double)App->LogicalWidth - 1);
    App->Pointer.Y = CLAMP(Y, 0.0, (double)App->LogicalHeight - 1);
    App->Pointer.Time = Time;
    PointerRefresh(true);
}

static void
DismissPopups(surface_window* Target)
{
    connection* Connection = Target ? Target->Connection : nullptr;

    for (uint32_t i = 0; i < MAX_POPUPS; ++i) {
        popup* Popup = &App->Popups[i];
        if (!Popup->Handle || !Popup->GrabOrder || Popup->Connection == Connection)
            continue;

        Popup->GrabOrder = 0;
        wayland_buffer* Cmd = &App->WaylandCmd;
        WAYLAND_PUSH(Cmd, Popup->Id, POPUP_POPUP_DONE);
        WaylandSubmit(Popup->Connection, Cmd);
    }
}

static void
PointerButton(uint32_t Button, bool Pressed, uint32_t Time)
{
    if (App->InputSuspended)
        return;

    if (Pressed && App->Menu.Open && !App->Pointer.ButtonsDown) {
        MenuClose();
        return;
    }

    if (Pressed) {
        if (!App->Pointer.ButtonsDown)
            PointerRefresh(false);

        ++App->Pointer.ButtonsDown;
    } else if (App->Pointer.ButtonsDown) {
        --App->Pointer.ButtonsDown;
    } else {
        return;
    }

    surface_window* Target = WindowFromHandle(App->Pointer.Focus);

    if (Pressed)
        DismissPopups(Target);

    client* Client = WindowClient(Target);
    if (Pressed && Button == BTN_LEFT && Client)
        ActivateClicked(Client);

    if (Pressed && Button == BTN_LEFT && !Target && OverviewSelect(App->Pointer.X, App->Pointer.Y))
        LayoutChanged(false);

    if (Target) {
        uint32_t Serial = NextSerial();
        uint32_t State = Pressed ? POINTER_BUTTON_PRESSED : POINTER_BUTTON_RELEASED;

        connection* Connection = Target->Connection;
        wayland_buffer* Cmd = &App->WaylandCmd;
        for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(Connection, Object_Pointer, ObjectId));) {
            WAYLAND_PUSH(Cmd, ObjectId, POINTER_BUTTON, WIRE_UINT(Serial), WIRE_UINT(Time), WIRE_UINT(Button),
                         WIRE_UINT(State));
            PointerFrame(Connection, Cmd, ObjectId);
            WaylandSubmit(Connection, Cmd);
        }
    }

    if (!Pressed && !App->Pointer.ButtonsDown)
        PointerRefresh(false);
}

static void
RunBinding(binding* Binding)
{
    switch (Binding->Command) {
    case Command_Action: {
        RunAction(Binding->Action, Binding->Arg);
    } break;

    case Command_Close: {
        uint64_t Now = GetMonoTimeMillis();
        bool Debounced = Now - App->Keyboard.LastCloseMs < CLOSE_DEBOUNCE_MS;
        App->Keyboard.LastCloseMs = Now;

        uint16_t Id = LayoutActiveStack(&App->Layout)->ActiveClient;
        if (Debounced || !Id)
            return;

        if (Id > MAX_CLIENTS) {
            LayoutRemoveClient(&App->Layout, Id);
            LayoutChanged(false);
        } else {
            ClientClose(ClientFromId(Id));
        }
    } break;

    case Command_Spawn: {
        char Program[sizeof(Binding->Program)];
        memcpy(Program, Binding->Program, sizeof(Program));
        Program[sizeof(Program) - 1] = 0;
        const char* Argv[] = {Program, nullptr};
        LaunchProgram(Argv);
    } break;

    case Command_Quit: {
        exit(0);
    } break;

    case Command_ToggleKeyboardLayout: {
        uint32_t Group = App->Keyboard.Group == 0 ? 1 : 0;
        client* Client = ActiveClient();
        if (Client)
            Client->KeyboardGroup = Group;

        xkb_state_update_latched_locked(App->Keyboard.State, 0, 0, false, 0, 0, 0, true, (int32_t)Group);
        KeyboardUpdateModifiers();
    } break;

    case Command_ToggleMenu: {
        if (!App->InputSuspended)
            MenuToggle();
    } break;

    case Command_MenuKey: {
        MenuPress(Binding->Key, Binding->Mods, true);
    } break;

    default: {
    } break;
    }
}

static void
KeyboardRepeat(uint64_t Now)
{
    if (!App->Keyboard.RepeatAt || Now < App->Keyboard.RepeatAt)
        return;

    App->Keyboard.RepeatAt = 0;
    if (!App->Keyboard.RepeatKey)
        return;

    RunBinding(&App->Keyboard.RepeatBinding);
    App->Keyboard.RepeatAt = Now + 1000 / REPEAT_RATE;
}

static void
KeyboardKey(uint32_t Key, bool Pressed, uint32_t Time)
{
    if (Key >= KEY_CNT || App->InputSuspended)
        return;

    App->Keyboard.RepeatKey = 0;
    App->Keyboard.RepeatAt = 0;

    uint8_t Bit = (uint8_t)(1u << (Key % 8));
    uint8_t* Consumed = &App->Keyboard.Consumed[Key / 8];

    if (Pressed) {
        uint32_t Mods = 0;

        if (xkb_state_mod_index_is_active(App->Keyboard.State, App->Keyboard.ModSuper, XKB_STATE_MODS_EFFECTIVE) > 0)
            Mods |= BindingMod_Super;

        if (xkb_state_mod_index_is_active(App->Keyboard.State, App->Keyboard.ModAlt, XKB_STATE_MODS_EFFECTIVE) > 0)
            Mods |= BindingMod_Alt;

        if (xkb_state_mod_index_is_active(App->Keyboard.State, App->Keyboard.ModCtrl, XKB_STATE_MODS_EFFECTIVE) > 0)
            Mods |= BindingMod_Ctrl;

        if (xkb_state_mod_index_is_active(App->Keyboard.State, App->Keyboard.ModShift, XKB_STATE_MODS_EFFECTIVE) > 0)
            Mods |= BindingMod_Shift;

        uint32_t Vt = 0;

        for (uint32_t i = 0; i < COUNT(VtKeys) && Mods == (BindingMod_Ctrl | BindingMod_Alt); ++i) {
            if (VtKeys[i] == Key)
                Vt = i + 1;
        }

        binding* Binding = nullptr;

        for (uint32_t i = 0; i < COUNT(Bindings) && !App->Lock.Active && !Binding; ++i) {
            if (Bindings[i].Key == Key && Bindings[i].Mods == Mods)
                Binding = &Bindings[i];
        }

        uint64_t Now = GetMonoTimeMillis();

        if (App->Lock.Active && !App->Lock.Id && !Vt && Now - App->Lock.SpawnMs >= LOCK_RESPAWN_MS) {
            App->Lock.SpawnMs = Now;
            const char* Argv[] = {"nyla-lock", nullptr};
            LaunchProgram(Argv);
        }

        if (Vt) {
            *Consumed |= Bit;
            App->Kms.SwitchVt = Vt;
            return;
        }

        if (Binding) {
            *Consumed |= Bit;
            binding Run = *Binding;
            RunBinding(&Run);

            if (Run.Repeat) {
                App->Keyboard.RepeatBinding = Run;
                App->Keyboard.RepeatKey = Key;
                App->Keyboard.RepeatAt = Now + REPEAT_DELAY_MS;
            }

            return;
        }

        if (App->Menu.Open && !App->InputSuspended && xkb_keymap_key_repeats(App->Keyboard.Keymap, Key + 8)) {
            *Consumed |= Bit;
            MenuPress(Key, Mods, false);
            App->Keyboard.RepeatBinding = binding{Key, Mods, Command_MenuKey, Action_None, 0, true, ""};
            App->Keyboard.RepeatKey = Key;
            App->Keyboard.RepeatAt = Now + REPEAT_DELAY_MS;

            return;
        }
    } else if (*Consumed & Bit) {
        *Consumed &= (uint8_t)~Bit;
        return;
    }

    xkb_state_update_key(App->Keyboard.State, Key + 8, Pressed ? XKB_KEY_DOWN : XKB_KEY_UP);

    uint32_t At = 0;
    while (At < App->Keyboard.PressedCount && App->Keyboard.Pressed[At] != Key)
        ++At;

    if (!Pressed && At < App->Keyboard.PressedCount) {
        App->Keyboard.Pressed[At] = App->Keyboard.Pressed[--App->Keyboard.PressedCount];
    } else if (Pressed && At == App->Keyboard.PressedCount && At < MAX_PRESSED_KEYS) {
        App->Keyboard.Pressed[App->Keyboard.PressedCount++] = Key;
    }

    surface_window* Focus = App->InputSuspended ? nullptr : WindowFromHandle(App->Keyboard.Focus);
    if (Focus) {
        uint32_t Serial = NextSerial();
        uint32_t State = Pressed ? KEYBOARD_KEY_PRESSED : KEYBOARD_KEY_RELEASED;
        connection* Connection = Focus->Connection;
        wayland_buffer* Cmd = &App->WaylandCmd;
        for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(Connection, Object_Keyboard, ObjectId));) {
            WAYLAND_PUSH(Cmd, ObjectId, KEYBOARD_KEY, WIRE_UINT(Serial), WIRE_UINT(Time), WIRE_UINT(Key),
                         WIRE_UINT(State));
            WaylandSubmit(Connection, Cmd);
        }
    }

    KeyboardUpdateModifiers();
}

static void
InputSync()
{
    if (App->Lock.Active) {
        MenuClose();
        App->Overview.Open = false;
        DismissPopups(nullptr);
        LockSendLocked();
        App->Keyboard.RepeatKey = 0;
        App->Keyboard.RepeatAt = 0;
    }

    KeyboardSetFocus(KeyboardTarget());

    if (App->Pointer.Dirty || (App->Pointer.Focus && !WindowFromHandle(App->Pointer.Focus)))
        PointerRefresh(false);
}

static void
PointerSetCursor(connection* Connection, uint32_t ObjectId, uint32_t Serial, uint32_t WindowId, int32_t X,
                 int32_t Y)
{
    surface_window* Focus = WindowFromHandle(App->Pointer.Focus);
    if (!Focus || Focus->Connection != Connection)
        return;

    if (!WindowId) {
        PointerWriteCursor(0, CursorPicture_Arrow, 0, 0, true);
        return;
    }

    surface_window* Window = WindowFromObject(Connection, WindowId);
    if (Window->Kind != WindowKind_None && Window->Kind != WindowKind_Cursor) {
        WaylandError(Connection, ObjectId, POINTER_ERROR_ROLE, "surface already has a role");
        return;
    }

    if (Window->Kind == WindowKind_None)
        Window->Kind = WindowKind_Cursor;

    PointerWriteCursor(Window->Handle, CursorPicture_Arrow, X, Y, false);
}

static void
InputGetPointer(connection* Connection, uint32_t ObjectId, uint32_t Id)
{
    int32_t Version = WaylandVersion(Connection, ObjectId);
    if (!WaylandCreate(Connection, Id, Object_Pointer, Version, nullptr))
        return;

    surface_window* Focus = WindowFromHandle(App->Pointer.Focus);
    if (!Focus || Focus->Connection != Connection)
        return;

    uint32_t Serial = NextSerial();
    double X = App->Pointer.X - App->Pointer.OriginX;
    double Y = App->Pointer.Y - App->Pointer.OriginY;
    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, Id, POINTER_ENTER, WIRE_UINT(Serial), WIRE_UINT(Focus->Id), WIRE_FIXED(X), WIRE_FIXED(Y));
    PointerFrame(Connection, Cmd, Id);
    WaylandSubmit(Connection, Cmd);
}

static void
InputGetKeyboard(connection* Connection, uint32_t ObjectId, uint32_t Id)
{
    int32_t Version = WaylandVersion(Connection, ObjectId);
    if (!WaylandCreate(Connection, Id, Object_Keyboard, Version, nullptr))
        return;

    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, Id, KEYBOARD_KEYMAP, WIRE_UINT(KEYBOARD_KEYMAP_FORMAT_XKB_V1), WIRE_FD(App->Keyboard.KeymapFd),
                 WIRE_UINT(App->Keyboard.KeymapSize));

    if (Version >= KEYBOARD_REPEAT_INFO_SINCE)
        WAYLAND_PUSH(Cmd, Id, KEYBOARD_REPEAT_INFO, WIRE_INT(REPEAT_RATE), WIRE_INT(REPEAT_DELAY_MS));

    WaylandSubmit(Connection, Cmd);

    surface_window* Focus = WindowFromHandle(App->Keyboard.Focus);
    if (Focus && Focus->Connection == Connection)
        KeyboardEnter(Connection, Id, Focus);
}

static void
InputGetTouch(connection* Connection, uint32_t ObjectId, uint32_t Id)
{
    WaylandError(Connection, ObjectId, INPUT_ERROR_MISSING_CAPABILITY, "no touch");
}

static void
BindInput(connection* Connection, uint32_t ObjectId)
{
    uint32_t Version = WaylandVersion(Connection, ObjectId);
    wayland_buffer* Cmd = &App->WaylandCmd;

    WAYLAND_PUSH(Cmd, ObjectId, INPUT_CAPABILITIES, WIRE_UINT(INPUT_CAPABILITY_POINTER | INPUT_CAPABILITY_KEYBOARD));

    if (Version >= INPUT_NAME_SINCE)
        WAYLAND_PUSH(Cmd, ObjectId, INPUT_NAME, WIRE_STRING("seat0"));

    WaylandSubmit(Connection, Cmd);
}

static void
InputInit()
{
    xkb_context* Xkb = xkb_context_new(XKB_CONTEXT_NO_ENVIRONMENT_NAMES);
    ASSERT_ALWAYS(Xkb);

    xkb_rule_names Names{};
    Names.rules = "evdev";
    Names.model = "pc105";
    Names.layout = "us,de";
    Names.options = "lv3:ralt_alt";
    App->Keyboard.Keymap = xkb_keymap_new_from_names(Xkb, &Names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    ASSERT_ALWAYS(App->Keyboard.Keymap, "cannot compile the %s keymap", Names.layout);

    App->Keyboard.State = xkb_state_new(App->Keyboard.Keymap);
    ASSERT_ALWAYS(App->Keyboard.State);

    App->Keyboard.ModSuper = xkb_keymap_mod_get_index(App->Keyboard.Keymap, XKB_MOD_NAME_LOGO);
    App->Keyboard.ModAlt = xkb_keymap_mod_get_index(App->Keyboard.Keymap, XKB_MOD_NAME_ALT);
    App->Keyboard.ModCtrl = xkb_keymap_mod_get_index(App->Keyboard.Keymap, XKB_MOD_NAME_CTRL);
    App->Keyboard.ModShift = xkb_keymap_mod_get_index(App->Keyboard.Keymap, XKB_MOD_NAME_SHIFT);

    char* Text = xkb_keymap_get_as_string(App->Keyboard.Keymap, XKB_KEYMAP_FORMAT_TEXT_V1);
    ASSERT_ALWAYS(Text);
    App->Keyboard.KeymapSize = (uint32_t)strlen(Text) + 1;

    App->Keyboard.KeymapFd = memfd_create("nyla-wm-keymap", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    ASSERT_ALWAYS(App->Keyboard.KeymapFd >= 0);

    for (uint32_t Written = 0; Written < App->Keyboard.KeymapSize;) {
        ssize_t Size = write(App->Keyboard.KeymapFd, Text + Written, App->Keyboard.KeymapSize - Written);
        ASSERT_ALWAYS(Size > 0, "cannot write the keymap: %s", strerror(errno));
        Written += (uint32_t)Size;
    }

    MenuInit(&App->Menu, Xkb);

    int32_t Seals = F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL;
    ASSERT_ALWAYS(fcntl(App->Keyboard.KeymapFd, F_ADD_SEALS, Seals) == 0);
}

static connection*
SelectionWindowConnection(uint32_t Handle)
{
    surface_window* Window = WindowFromHandle(Handle);

    return Window ? Window->Connection : nullptr;
}

static void
SelectionSendCancelled(data_source* Source)
{
    wayland_buffer* Cmd = &App->WaylandCmd;
    switch (Source->Protocol) {
    case SourceProtocol_Data: {
        WAYLAND_PUSH(Cmd, Source->Id, DATA_SOURCE_CANCELLED);
    } break;

    case SourceProtocol_Primary: {
        WAYLAND_PUSH(Cmd, Source->Id, PRIMARY_SOURCE_CANCELLED);
    } break;

    default: {
        WAYLAND_PUSH(Cmd, Source->Id, CONTROL_SOURCE_CANCELLED);
    } break;
    }

    WaylandSubmit(Source->Connection, Cmd);
}

static void
SelectionChanged(uint32_t Kind)
{
    connection* Focus = SelectionWindowConnection(App->Keyboard.Focus);
    uint32_t Protocol = Kind == Selection_Clipboard ? SourceProtocol_Data : SourceProtocol_Primary;

    if (Focus && !Focus->Failed) {
        uint32_t DeviceKind = SelectionDeviceKinds[Protocol];
        for (uint32_t Id = 0; (Id = WaylandNextOf(Focus, DeviceKind, Id));)
            SelectionSendOffer(Focus, Id, Protocol, Kind);
    }

    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        connection* Connection = &App->Connections[i];
        if (!Connection->Used || Connection->Failed)
            continue;

        for (uint32_t Id = 0; (Id = WaylandNextOf(Connection, Object_ControlDevice, Id));)
            SelectionSendOffer(Connection, Id, SourceProtocol_Control, Kind);
    }
}

static void
SelectionReplace(uint32_t Kind, data_source* Source)
{
    selection* Selection = &App->Selections[Kind];
    data_source* Old = SourceFromHandle(Selection->Source);
    if (Old == Source)
        return;

    if (Old)
        SelectionSendCancelled(Old);

    if (Source) {
        Source->Kind = Kind;
        Source->Set = true;
    }

    Selection->Source = Source ? SourceHandle(Source) : 0;
    SelectionChanged(Kind);
}

static void
SelectionSet(connection* Connection, uint32_t Kind, uint32_t SourceId, uint32_t Serial)
{
    data_source* Source = SourceId ? (data_source*)WaylandData(Connection, SourceId) : nullptr;
    bool Focused =
        Connection == SelectionWindowConnection(App->Keyboard.Focus) || Connection == SelectionWindowConnection(App->Pointer.Focus);
    bool BeforeLeave = Connection == App->Keyboard.LeftConnection && (int32_t)(App->Keyboard.LeftSerial - Serial) > 0;

    if (Focused || BeforeLeave) {
        SelectionReplace(Kind, Source);
    } else if (Source) {
        SelectionSendCancelled(Source);
    }
}

static void
DestroySource(connection* Connection, uint32_t ObjectId)
{
    data_source* Source = (data_source*)WaylandData(Connection, ObjectId);
    WaylandRemove(Connection, ObjectId);
    selection* Selection = &App->Selections[Source->Kind];
    bool Current = Selection->Source == SourceHandle(Source);

    Source->Used = false;
    if (!Current)
        return;

    Selection->Source = 0;
    SelectionChanged(Source->Kind);
}

static void
SourceOffer(connection* Connection, uint32_t ObjectId, const char* Mime)
{
    data_source* Source = (data_source*)WaylandData(Connection, ObjectId);
    uint32_t Size = (uint32_t)strnlen(Mime, SOURCE_MIMES_SIZE) + 1;
    if (Size > SOURCE_MIMES_SIZE - Source->MimesSize)
        return;

    memcpy(Source->Mimes + Source->MimesSize, Mime, Size);
    Source->MimesSize += Size;
}

static void
SelectionCreateSource(connection* Connection, uint32_t Manager, uint32_t Id, uint32_t Protocol)
{
    data_source* Source = nullptr;

    for (uint32_t i = 0; i < COUNT(App->Sources) && !Source; ++i) {
        if (!App->Sources[i].Used)
            Source = &App->Sources[i];
    }

    if (!Source) {
        LOG("nyla-wm: out of data sources");
        WaylandNoMemory(Connection);
        return;
    }

    if (!WaylandCreate(Connection, Id, SelectionSourceKinds[Protocol], WaylandVersion(Connection, Manager), Source))
        return;

    *Source = data_source{};
    Source->Used = true;
    Source->Generation = NextGeneration();
    Source->Protocol = Protocol;
    Source->Kind = Protocol == SourceProtocol_Primary ? Selection_Primary : Selection_Clipboard;
    Source->Connection = Connection;
    Source->Id = (uint16_t)Id;
}

static void
DataDeviceStartDrag(connection* Connection, uint32_t ObjectId, uint32_t Source, uint32_t Origin,
                    uint32_t Icon, uint32_t Serial)
{
    if (!Source)
        return;

    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, Source, DATA_SOURCE_CANCELLED);
    WaylandSubmit(Connection, Cmd);
}

static void
DataDeviceSetSelection(connection* Connection, uint32_t ObjectId, uint32_t Source, uint32_t Serial)
{
    SelectionSet(Connection, Selection_Clipboard, Source, Serial);
}

static void
SelectionGetDevice(connection* Connection, uint32_t Manager, uint32_t Id, uint32_t Protocol)
{
    if (!WaylandCreate(Connection, Id, SelectionDeviceKinds[Protocol], WaylandVersion(Connection, Manager), nullptr))
        return;

    if (Protocol == SourceProtocol_Control) {

        for (uint32_t Kind = 0; Kind < Selection_Count; ++Kind)
            SelectionSendOffer(Connection, Id, SourceProtocol_Control, Kind);

        return;
    }

    uint32_t Kind = Protocol == SourceProtocol_Data ? Selection_Clipboard : Selection_Primary;

    if (SelectionWindowConnection(App->Keyboard.Focus) == Connection)
        SelectionSendOffer(Connection, Id, Protocol, Kind);
}

static void
DataOfferRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case DATA_OFFER_ACCEPT: {
        WaylandUint(Connection, M);
        WaylandStringOrNull(Connection, M);
        if (!WaylandEndRequest(Connection, M)) {
            return;
        }

    } break;

    case DATA_OFFER_RECEIVE: {
        char* Mime = WaylandString(Connection, M);
        int Fd = WaylandFd(Connection, M);
        if (!WaylandEndRequest(Connection, M)) {
            if (Fd >= 0)
                IoUringClose(Fd);

            return;
        }

        OfferReceive(Connection, M->Object, Mime, Fd);
    } break;

    case DATA_OFFER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case DATA_OFFER_FINISH: {
        if (!WaylandRequireVersion(Connection, M, 3))
            return;

    } break;

    case DATA_OFFER_SET_ACTIONS: {
        if (!WaylandRequireVersion(Connection, M, 3))
            return;

        WaylandUint(Connection, M);
        uint32_t Preferred = WaylandUint(Connection, M);
        (void)Preferred;
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
PointerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case POINTER_SET_CURSOR: {
        uint32_t Serial = WaylandUint(Connection, M);
        uint32_t WindowId = WaylandObjectOrNull(Connection, M, Object_Window);
        int32_t X = WaylandInt(Connection, M);
        int32_t Y = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PointerSetCursor(Connection, M->Object, Serial, WindowId, X, Y);
    } break;

    case POINTER_RELEASE: {
        if (!WaylandRequireVersion(Connection, M, 3))
            return;

        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
KeyboardRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case KEYBOARD_RELEASE: {
        if (!WaylandRequireVersion(Connection, M, 3))
            return;

        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
InputRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case INPUT_GET_POINTER: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            InputGetPointer(Connection, M->Object, Id);
    } break;

    case INPUT_GET_KEYBOARD: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            InputGetKeyboard(Connection, M->Object, Id);
    } break;

    case INPUT_GET_TOUCH: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            InputGetTouch(Connection, M->Object, Id);
    } break;

    case INPUT_RELEASE: {
        if (!WaylandRequireVersion(Connection, M, 5))
            return;

        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
DataSourceRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case DATA_SOURCE_OFFER: {
        char* Mime = WaylandString(Connection, M);
        if (WaylandEndRequest(Connection, M))
            SourceOffer(Connection, M->Object, Mime);
    } break;

    case DATA_SOURCE_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroySource(Connection, M->Object);
    } break;

    case DATA_SOURCE_SET_ACTIONS: {
        if (!WaylandRequireVersion(Connection, M, 3))
            return;

        uint32_t Actions = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            (void)Actions;
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
DataDeviceRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case DATA_DEVICE_START_DRAG: {
        uint32_t Source = WaylandObjectOrNull(Connection, M, Object_DataSource);
        uint32_t Origin = WaylandObject(Connection, M, Object_Window);
        uint32_t Icon = WaylandObjectOrNull(Connection, M, Object_Window);
        uint32_t Serial = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            DataDeviceStartDrag(Connection, M->Object, Source, Origin, Icon, Serial);
    } break;

    case DATA_DEVICE_SET_SELECTION: {
        uint32_t Source = WaylandObjectOrNull(Connection, M, Object_DataSource);
        uint32_t Serial = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            DataDeviceSetSelection(Connection, M->Object, Source, Serial);
    } break;

    case DATA_DEVICE_RELEASE: {
        if (!WaylandRequireVersion(Connection, M, 2))
            return;

        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
DataManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case DATA_MANAGER_CREATE_DATA_SOURCE: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            SelectionCreateSource(Connection, M->Object, Id, SourceProtocol_Data);
    } break;

    case DATA_MANAGER_GET_DATA_DEVICE: {
        uint32_t Id = WaylandUint(Connection, M);
        WaylandObject(Connection, M, Object_Input);
        if (WaylandEndRequest(Connection, M))
            SelectionGetDevice(Connection, M->Object, Id, SourceProtocol_Data);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}
