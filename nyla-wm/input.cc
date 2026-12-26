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
    {KEY_P, BindingMod_Super, Command_Action, Action_ToggleOverview, 0, false, ""},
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
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    uint32_t Serial = NextSerial();
    WAYLAND_PUSH(Cmd, ObjectId, KEYBOARD_ENTER, WIRE_UINT(Serial), WIRE_UINT(Window->Id),
                 WIRE_ARRAY(Keyboard->Pressed, Keyboard->PressedCount * sizeof(Keyboard->Pressed[0])));
    WAYLAND_PUSH(Cmd, ObjectId, KEYBOARD_MODIFIERS, WIRE_UINT(Serial), WIRE_UINT(Keyboard->Depressed),
                 WIRE_UINT(Keyboard->Latched), WIRE_UINT(Keyboard->Locked), WIRE_UINT(Keyboard->Group));
    WaylandSubmit(Connection, Cmd);
}

static void
KeyboardUpdateModifiers()
{
    uint32_t Depressed = xkb_state_serialize_mods(Keyboard->State, XKB_STATE_MODS_DEPRESSED);
    uint32_t Latched = xkb_state_serialize_mods(Keyboard->State, XKB_STATE_MODS_LATCHED);
    uint32_t Locked = xkb_state_serialize_mods(Keyboard->State, XKB_STATE_MODS_LOCKED);
    uint32_t Group = xkb_state_serialize_layout(Keyboard->State, XKB_STATE_LAYOUT_EFFECTIVE);

    if (Depressed == Keyboard->Depressed && Latched == Keyboard->Latched && Locked == Keyboard->Locked &&
        Group == Keyboard->Group)
        return;

    if (Group != Keyboard->Group)
        Wm->RenderDirty = true;

    Keyboard->Depressed = Depressed;
    Keyboard->Latched = Latched;
    Keyboard->Locked = Locked;
    Keyboard->Group = Group;

    surface_window* Focus = WindowFromHandle(Keyboard->Focus);
    if (!Focus)
        return;

    connection* Connection = Focus->Connection;
    uint32_t Serial = NextSerial();
    wayland_buffer* Cmd = &Wm->WaylandCmd;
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
    if (Wm->InputSuspended || Wm->Menu.Open)
        return nullptr;

    if (Wm->Lock.Active) {
        surface_window* Lock = Wm->Lock.Window;

        return Lock && Lock->Mapped ? Lock : nullptr;
    }

    for (uint32_t i = Wm->WindowsCount; i > 0; --i) {
        surface_window* Window = &Wm->Windows[i - 1];
        if (Window->Handle && Window->PanelId && Window->Panel.Depth >= 2 && Window->Panel.Keyboard &&
            Window->Mapped)
            return Window;
    }

    client* Client = ActiveClient();
    if (!Client || !Client->Window || Wm->Overview.Open)
        return nullptr;

    popup* Grab = nullptr;

    for (uint32_t i = 0; i < MAX_POPUPS; ++i) {
        popup* Popup = &Wm->Popups[i];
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
    return MakeHandle(Source->Generation, (uint32_t)(Source - Wm->Sources));
}

static data_source*
SourceFromHandle(uint32_t Handle)
{
    uint32_t Slot = HandleSlot(Handle);
    if (!Handle || Slot >= COUNT(Wm->Sources))
        return nullptr;

    data_source* Source = &Wm->Sources[Slot];
    if (!Source->Used || SourceHandle(Source) != Handle)
        return nullptr;

    return Source;
}

static void
OfferReceive(connection* Connection, uint32_t ObjectId, const char* Mime, int32_t Fd)
{
    uint32_t Handle = (uint32_t)(uintptr_t)WaylandData(Connection, ObjectId);
    data_source* Source = SourceFromHandle(Handle);
    bool Current = Source && Wm->Selections[Source->Kind].Source == Handle;
    uint32_t At = 0;

    while (Current && At < Source->MimesSize && strcmp(Source->Mimes + At, Mime))
        At += (uint32_t)strlen(Source->Mimes + At) + 1;

    if (!Current || At >= Source->MimesSize) {
        IoUringClose(Fd);
        return;
    }

    wayland_buffer* Cmd = &Wm->WaylandCmd;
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

    data_source* Source = SourceFromHandle(Wm->Selections[Kind].Source);
    uint32_t Offer = 0;
    wayland_buffer* Cmd = &Wm->WaylandCmd;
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
    if (Handle == Keyboard->Focus)
        return;

    surface_window* Old = WindowFromHandle(Keyboard->Focus);
    connection* OldConnection = Old ? Old->Connection : nullptr;
    if (Old) {
        uint32_t Serial = NextSerial();
        Keyboard->LeftConnection = OldConnection;
        Keyboard->LeftSerial = Serial;

        wayland_buffer* Cmd = &Wm->WaylandCmd;
        for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(OldConnection, Object_Keyboard, ObjectId));) {
            WAYLAND_PUSH(Cmd, ObjectId, KEYBOARD_LEAVE, WIRE_UINT(Serial), WIRE_UINT(Old->Id));
            WaylandSubmit(OldConnection, Cmd);
        }
    }

    Keyboard->Focus = 0;
    if (!Target)
        return;

    client* Client = WindowClient(Target);
    if (Client) {
        xkb_state_update_latched_locked(Keyboard->State, 0, 0, false, 0, 0, 0, true, (int32_t)Client->KeyboardGroup);
        KeyboardUpdateModifiers();
    }

    Keyboard->Focus = Handle;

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
    Wm->Layout.HoldScroll = HoldScroll;
    Wm->LayoutDirty = true;
    KeyboardSetFocus(KeyboardTarget());
}

static void
ActivateClicked(client* Client)
{
    uint16_t Id = ClientId(Client);
    layout* Layout = &Wm->Layout;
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
    layout* Layout = &Wm->Layout;

    switch (Action) {
    case Action_MoveStack: {
        LayoutMoveStack(Layout, Wm->Overview.Open ? OverviewStackDelta(Arg) : Arg);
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
        Wm->Overview.Open = !Wm->Overview.Open;
        Pointer->Dirty = true;
    } break;

    case Action_ToggleMirror: {
        if (Kms)
            Kms->ToggleMirror = true;
    } break;

    default: {
    } break;
    }

    LayoutChanged(false);
}

static void
PointerWriteCursor(uint32_t Cursor, int32_t HotspotX, int32_t HotspotY, bool Hidden)
{
    if (Pointer->CursorWindow == Cursor && Pointer->HotspotX == HotspotX && Pointer->HotspotY == HotspotY &&
        Pointer->CursorHidden == Hidden)
        return;

    Wm->RenderDirty = true;
    Pointer->CursorWindow = Cursor;
    Pointer->HotspotX = HotspotX;
    Pointer->HotspotY = HotspotY;
    Pointer->CursorHidden = Hidden;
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
    Pointer->Dirty = false;

    surface_window* Current = WindowFromHandle(Pointer->Focus);
    bool Held = !Wm->InputSuspended && Pointer->ButtonsDown && Current &&
                (!Wm->Lock.Active || WindowInLock(Current)) && !OverviewCovers(Current);

    uint32_t Count = Wm->InputSuspended ? 0 : Wm->HitsCount;
    window_hit* Hit = nullptr;

    for (uint32_t i = Count; i-- > 0 && !Hit;) {
        window_hit* Entry = &Wm->Hits[i];
        if (Held) {
            if (Entry->Window == Pointer->Focus)
                Hit = Entry;

            continue;
        }

        rect Visible = Entry->Visible;
        if (Pointer->X < Visible.X || Pointer->Y < Visible.Y || Pointer->X >= (double)Visible.X + Visible.Width ||
            Pointer->Y >= (double)Visible.Y + Visible.Height)
            continue;

        surface_window* Window = WindowFromHandle(Entry->Window);
        if (!Window || (Wm->Lock.Active && !WindowInLock(Window)) || OverviewCovers(Window))
            continue;

        if (WindowAcceptsInput(Window, Pointer->X - Entry->X, Pointer->Y - Entry->Y))
            Hit = Entry;
    }

    surface_window* Target = Held ? Current : Hit ? WindowFromHandle(Hit->Window) : nullptr;
    int32_t OriginX = Hit ? Hit->X : Held ? Pointer->OriginX : 0;
    int32_t OriginY = Hit ? Hit->Y : Held ? Pointer->OriginY : 0;
    double LocalX = Pointer->X - OriginX;
    double LocalY = Pointer->Y - OriginY;

    if (Target && Target == Current) {
        bool Shifted = OriginX != Pointer->OriginX || OriginY != Pointer->OriginY;
        Pointer->OriginX = OriginX;
        Pointer->OriginY = OriginY;
        if (!Moved && !Shifted)
            return;

        connection* Connection = Target->Connection;
        wayland_buffer* Cmd = &Wm->WaylandCmd;
        for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(Connection, Object_Pointer, ObjectId));) {
            WAYLAND_PUSH(Cmd, ObjectId, POINTER_MOTION, WIRE_UINT(Pointer->Time), WIRE_FIXED(LocalX),
                         WIRE_FIXED(LocalY));
            PointerFrame(Connection, Cmd, ObjectId);
            WaylandSubmit(Connection, Cmd);
        }

        return;
    }

    if (Current) {
        uint32_t Serial = NextSerial();

        connection* Connection = Current->Connection;
        wayland_buffer* Cmd = &Wm->WaylandCmd;
        for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(Connection, Object_Pointer, ObjectId));) {
            WAYLAND_PUSH(Cmd, ObjectId, POINTER_LEAVE, WIRE_UINT(Serial), WIRE_UINT(Current->Id));
            PointerFrame(Connection, Cmd, ObjectId);
            WaylandSubmit(Connection, Cmd);
        }
    }

    Pointer->Focus = Target ? Target->Handle : 0;
    Pointer->OriginX = OriginX;
    Pointer->OriginY = OriginY;
    PointerWriteCursor(0, 0, 0, false);

    if (!Target)
        return;

    uint32_t Serial = NextSerial();

    connection* Connection = Target->Connection;
    wayland_buffer* Cmd = &Wm->WaylandCmd;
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
    Pointer->X = CLAMP(X, 0.0, (double)Wm->LogicalWidth - 1);
    Pointer->Y = CLAMP(Y, 0.0, (double)Wm->LogicalHeight - 1);
    Pointer->Time = Time;
    PointerRefresh(true);
}

static void
DismissPopups(surface_window* Target)
{
    connection* Connection = Target ? Target->Connection : nullptr;

    for (uint32_t i = 0; i < MAX_POPUPS; ++i) {
        popup* Popup = &Wm->Popups[i];
        if (!Popup->Handle || !Popup->GrabOrder || Popup->Connection == Connection)
            continue;

        Popup->GrabOrder = 0;
        wayland_buffer* Cmd = &Wm->WaylandCmd;
        WAYLAND_PUSH(Cmd, Popup->Id, POPUP_POPUP_DONE);
        WaylandSubmit(Popup->Connection, Cmd);
    }
}

static void
PointerButton(uint32_t Button, bool Pressed, uint32_t Time)
{
    if (Wm->InputSuspended)
        return;

    if (Pressed && Wm->Menu.Open && !Pointer->ButtonsDown) {
        MenuClose();
        return;
    }

    if (Pressed) {
        if (!Pointer->ButtonsDown)
            PointerRefresh(false);

        ++Pointer->ButtonsDown;
    } else if (Pointer->ButtonsDown) {
        --Pointer->ButtonsDown;
    } else {
        return;
    }

    surface_window* Target = WindowFromHandle(Pointer->Focus);

    if (Pressed)
        DismissPopups(Target);

    client* Client = WindowClient(Target);
    if (Pressed && Button == BTN_LEFT && Client)
        ActivateClicked(Client);

    if (Pressed && Button == BTN_LEFT && !Target && OverviewSelect(Pointer->X, Pointer->Y))
        LayoutChanged(false);

    if (Target) {
        uint32_t Serial = NextSerial();
        uint32_t State = Pressed ? POINTER_BUTTON_PRESSED : POINTER_BUTTON_RELEASED;

        connection* Connection = Target->Connection;
        wayland_buffer* Cmd = &Wm->WaylandCmd;
        for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(Connection, Object_Pointer, ObjectId));) {
            WAYLAND_PUSH(Cmd, ObjectId, POINTER_BUTTON, WIRE_UINT(Serial), WIRE_UINT(Time), WIRE_UINT(Button),
                         WIRE_UINT(State));
            PointerFrame(Connection, Cmd, ObjectId);
            WaylandSubmit(Connection, Cmd);
        }
    }

    if (!Pressed && !Pointer->ButtonsDown)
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
        bool Debounced = Now - Keyboard->LastCloseMs < CLOSE_DEBOUNCE_MS;
        Keyboard->LastCloseMs = Now;

        client* Client = ActiveClient();
        if (!Debounced && Client)
            ClientClose(Client);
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
        uint32_t Group = Keyboard->Group == 0 ? 1 : 0;
        client* Client = ActiveClient();
        if (Client)
            Client->KeyboardGroup = Group;

        xkb_state_update_latched_locked(Keyboard->State, 0, 0, false, 0, 0, 0, true, (int32_t)Group);
        KeyboardUpdateModifiers();
    } break;

    case Command_ToggleMenu: {
        if (!Wm->InputSuspended)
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
    if (!Keyboard->RepeatAt || Now < Keyboard->RepeatAt)
        return;

    Keyboard->RepeatAt = 0;
    if (!Keyboard->RepeatKey)
        return;

    RunBinding(&Keyboard->RepeatBinding);
    Keyboard->RepeatAt = Now + 1000 / REPEAT_RATE;
}

static void
KeyboardKey(uint32_t Key, bool Pressed, uint32_t Time)
{
    if (Key >= KEY_CNT || Wm->InputSuspended)
        return;

    Keyboard->RepeatKey = 0;
    Keyboard->RepeatAt = 0;

    uint8_t Bit = (uint8_t)(1u << (Key % 8));
    uint8_t* Consumed = &Keyboard->Consumed[Key / 8];

    if (Pressed) {
        uint32_t Mods = 0;

        if (xkb_state_mod_index_is_active(Keyboard->State, Keyboard->ModSuper, XKB_STATE_MODS_EFFECTIVE) > 0)
            Mods |= BindingMod_Super;

        if (xkb_state_mod_index_is_active(Keyboard->State, Keyboard->ModAlt, XKB_STATE_MODS_EFFECTIVE) > 0)
            Mods |= BindingMod_Alt;

        if (xkb_state_mod_index_is_active(Keyboard->State, Keyboard->ModCtrl, XKB_STATE_MODS_EFFECTIVE) > 0)
            Mods |= BindingMod_Ctrl;

        if (xkb_state_mod_index_is_active(Keyboard->State, Keyboard->ModShift, XKB_STATE_MODS_EFFECTIVE) > 0)
            Mods |= BindingMod_Shift;

        uint32_t Vt = 0;

        for (uint32_t i = 0; i < COUNT(VtKeys) && Mods == (BindingMod_Ctrl | BindingMod_Alt); ++i) {
            if (VtKeys[i] == Key)
                Vt = i + 1;
        }

        binding* Binding = nullptr;

        for (uint32_t i = 0; i < COUNT(Bindings) && !Wm->Lock.Active && !Binding; ++i) {
            if (Bindings[i].Key == Key && Bindings[i].Mods == Mods)
                Binding = &Bindings[i];
        }

        uint64_t Now = GetMonoTimeMillis();

        if (Wm->Lock.Active && !Wm->Lock.Id && !Vt && Now - Wm->Lock.SpawnMs >= LOCK_RESPAWN_MS) {
            Wm->Lock.SpawnMs = Now;
            const char* Argv[] = {"nyla-lock", nullptr};
            LaunchProgram(Argv);
        }

        if (Vt) {
            *Consumed |= Bit;
            if (!Wm->Headless && ioctl(STDIN_FILENO, VT_ACTIVATE, Vt) != 0)
                LOG("nyla-wm: cannot switch to VT %u: %s", Vt, strerror(errno));

            return;
        }

        if (Binding) {
            *Consumed |= Bit;
            binding Run = *Binding;
            RunBinding(&Run);

            if (Run.Repeat) {
                Keyboard->RepeatBinding = Run;
                Keyboard->RepeatKey = Key;
                Keyboard->RepeatAt = Now + REPEAT_DELAY_MS;
            }

            return;
        }

        if (Wm->Menu.Open && !Wm->InputSuspended && xkb_keymap_key_repeats(Keyboard->Keymap, Key + 8)) {
            *Consumed |= Bit;
            MenuPress(Key, Mods, false);
            Keyboard->RepeatBinding = binding{Key, Mods, Command_MenuKey, Action_None, 0, true, ""};
            Keyboard->RepeatKey = Key;
            Keyboard->RepeatAt = Now + REPEAT_DELAY_MS;

            return;
        }
    } else if (*Consumed & Bit) {
        *Consumed &= (uint8_t)~Bit;
        return;
    }

    xkb_state_update_key(Keyboard->State, Key + 8, Pressed ? XKB_KEY_DOWN : XKB_KEY_UP);

    uint32_t At = 0;
    while (At < Keyboard->PressedCount && Keyboard->Pressed[At] != Key)
        ++At;

    if (!Pressed && At < Keyboard->PressedCount) {
        Keyboard->Pressed[At] = Keyboard->Pressed[--Keyboard->PressedCount];
    } else if (Pressed && At == Keyboard->PressedCount && At < MAX_PRESSED_KEYS) {
        Keyboard->Pressed[Keyboard->PressedCount++] = Key;
    }

    surface_window* Focus = Wm->InputSuspended ? nullptr : WindowFromHandle(Keyboard->Focus);
    if (Focus) {
        uint32_t Serial = NextSerial();
        uint32_t State = Pressed ? KEYBOARD_KEY_PRESSED : KEYBOARD_KEY_RELEASED;
        connection* Connection = Focus->Connection;
        wayland_buffer* Cmd = &Wm->WaylandCmd;
        for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(Connection, Object_Keyboard, ObjectId));) {
            WAYLAND_PUSH(Cmd, ObjectId, KEYBOARD_KEY, WIRE_UINT(Serial), WIRE_UINT(Time), WIRE_UINT(Key),
                         WIRE_UINT(State));
            WaylandSubmit(Connection, Cmd);
        }
    }

    KeyboardUpdateModifiers();
}

static void
InputScanDevices()
{
    DIR* Directory = Wm->InputSuspended ? nullptr : opendir(INPUT_DIRECTORY);
    if (!Directory)
        return;

    while (dirent* Entry = readdir(Directory)) {
        bool Known = false;
        for (uint32_t i = 0; i < COUNT(Wm->InputDevices); ++i)
            Known |= !strcmp(Wm->InputDevices[i].Name, Entry->d_name);

        char Path[300];
        snprintf(Path, sizeof(Path), "%s/%s", INPUT_DIRECTORY, Entry->d_name);
        if (Known || strncmp(Entry->d_name, "event", 5) != 0 || access(Path, R_OK | W_OK) != 0)
            continue;

        libinput_path_add_device(Wm->Libinput, Path);
    }

    closedir(Directory);
}

static void
InputDispatch()
{
    libinput_dispatch(Wm->Libinput);

    while (libinput_event* Event = libinput_get_event(Wm->Libinput)) {
        libinput_event_type Type = libinput_event_get_type(Event);

        switch (Type) {
        case LIBINPUT_EVENT_DEVICE_ADDED: {
            libinput_device* Device = libinput_event_get_device(Event);
            const char* Name = libinput_device_get_sysname(Device);
            input_device* Slot = nullptr;

            for (uint32_t i = 0; i < COUNT(Wm->InputDevices); ++i) {
                input_device* Entry = &Wm->InputDevices[i];
                if (!strcmp(Entry->Name, Name)) {
                    Slot = Entry;
                    break;
                }

                if (!Entry->Name[0] && !Slot)
                    Slot = Entry;
            }

            if (Slot) {
                snprintf(Slot->Name, sizeof(Slot->Name), "%s", Name);
                Slot->Device = Device;
            }
        } break;

        case LIBINPUT_EVENT_DEVICE_REMOVED: {
            libinput_device* Device = libinput_event_get_device(Event);

            for (uint32_t i = 0; i < COUNT(Wm->InputDevices); ++i) {
                if (Wm->InputDevices[i].Device == Device)
                    Wm->InputDevices[i] = input_device{};
            }
        } break;

        case LIBINPUT_EVENT_KEYBOARD_KEY: {
            libinput_event_keyboard* KeyEvent = libinput_event_get_keyboard_event(Event);
            bool Pressed = libinput_event_keyboard_get_key_state(KeyEvent) == LIBINPUT_KEY_STATE_PRESSED;
            uint32_t Count = libinput_event_keyboard_get_seat_key_count(KeyEvent);
            uint32_t Time = libinput_event_keyboard_get_time(KeyEvent);
            if (Count == (Pressed ? 1u : 0u))
                KeyboardKey(libinput_event_keyboard_get_key(KeyEvent), Pressed, Time);
        } break;

        case LIBINPUT_EVENT_POINTER_MOTION: {
            libinput_event_pointer* PointerEvent = libinput_event_get_pointer_event(Event);
            double Scale = 120.0 / MAX(ScreenScale(&Wm->Screen), 120u);
            double X = Pointer->X + libinput_event_pointer_get_dx(PointerEvent) * Scale;
            double Y = Pointer->Y + libinput_event_pointer_get_dy(PointerEvent) * Scale;
            PointerMoveTo(X, Y, libinput_event_pointer_get_time(PointerEvent));
        } break;

        case LIBINPUT_EVENT_POINTER_MOTION_ABSOLUTE: {
            libinput_event_pointer* PointerEvent = libinput_event_get_pointer_event(Event);
            double X = libinput_event_pointer_get_absolute_x_transformed(PointerEvent, Wm->LogicalWidth);
            double Y = libinput_event_pointer_get_absolute_y_transformed(PointerEvent, Wm->LogicalHeight);
            PointerMoveTo(X, Y, libinput_event_pointer_get_time(PointerEvent));
        } break;

        case LIBINPUT_EVENT_POINTER_BUTTON: {
            libinput_event_pointer* PointerEvent = libinput_event_get_pointer_event(Event);
            bool Pressed = libinput_event_pointer_get_button_state(PointerEvent) == LIBINPUT_BUTTON_STATE_PRESSED;
            uint32_t Count = libinput_event_pointer_get_seat_button_count(PointerEvent);
            uint32_t Time = libinput_event_pointer_get_time(PointerEvent);
            if (Count == (Pressed ? 1u : 0u))
                PointerButton(libinput_event_pointer_get_button(PointerEvent), Pressed, Time);
        } break;

        case LIBINPUT_EVENT_POINTER_SCROLL_WHEEL:
        case LIBINPUT_EVENT_POINTER_SCROLL_FINGER:
        case LIBINPUT_EVENT_POINTER_SCROLL_CONTINUOUS: {
            surface_window* Target = WindowFromHandle(Pointer->Focus);
            if (Wm->InputSuspended || !Target)
                break;

            libinput_event_pointer* PointerEvent = libinput_event_get_pointer_event(Event);
            libinput_pointer_axis Axes[2]{LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL,
                                         LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL};
            bool Wheel = Type == LIBINPUT_EVENT_POINTER_SCROLL_WHEEL;
            uint32_t Source = Wheel ? POINTER_AXIS_SOURCE_WHEEL : POINTER_AXIS_SOURCE_CONTINUOUS;
            double Values[2]{};
            int32_t Steps[2]{};
            bool Has[2]{};

            if (Type == LIBINPUT_EVENT_POINTER_SCROLL_FINGER)
                Source = POINTER_AXIS_SOURCE_FINGER;

            for (uint32_t Axis = 0; Axis < 2; ++Axis) {
                Has[Axis] = libinput_event_pointer_has_axis(PointerEvent, Axes[Axis]);
                if (!Has[Axis])
                    continue;

                Values[Axis] = libinput_event_pointer_get_scroll_value(PointerEvent, Axes[Axis]);
                if (Wheel)
                    Steps[Axis] = (int32_t)libinput_event_pointer_get_scroll_value_v120(PointerEvent, Axes[Axis]);
            }

            uint32_t Time = libinput_event_pointer_get_time(PointerEvent);
            connection* Connection = Target->Connection;

            wayland_buffer* Cmd = &Wm->WaylandCmd;
            for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(Connection, Object_Pointer, ObjectId));) {
                int32_t Version = WaylandVersion(Connection, ObjectId);
                if (Version >= POINTER_AXIS_SOURCE_SINCE)
                    WAYLAND_PUSH(Cmd, ObjectId, POINTER_AXIS_SOURCE, WIRE_UINT(Source));

                for (uint32_t Axis = 0; Axis < 2; ++Axis) {
                    if (!Has[Axis])
                        continue;

                    if (Version >= POINTER_AXIS_RELATIVE_DIRECTION_SINCE)
                        WAYLAND_PUSH(Cmd, ObjectId, POINTER_AXIS_RELATIVE_DIRECTION, WIRE_UINT(Axis),
                                     WIRE_UINT(POINTER_AXIS_RELATIVE_DIRECTION_IDENTICAL));

                    if (Wheel && Version >= POINTER_AXIS_VALUE120_SINCE) {
                        WAYLAND_PUSH(Cmd, ObjectId, POINTER_AXIS_VALUE120, WIRE_UINT(Axis), WIRE_INT(Steps[Axis]));
                    } else if (Wheel && Steps[Axis] / 120 && Version >= POINTER_AXIS_DISCRETE_SINCE) {
                        WAYLAND_PUSH(Cmd, ObjectId, POINTER_AXIS_DISCRETE, WIRE_UINT(Axis),
                                     WIRE_INT(Steps[Axis] / 120));
                    }

                    if (Values[Axis] == 0 && !Wheel) {
                        if (Version >= POINTER_AXIS_STOP_SINCE)
                            WAYLAND_PUSH(Cmd, ObjectId, POINTER_AXIS_STOP, WIRE_UINT(Time), WIRE_UINT(Axis));

                        continue;
                    }

                    WAYLAND_PUSH(Cmd, ObjectId, POINTER_AXIS, WIRE_UINT(Time), WIRE_UINT(Axis),
                                 WIRE_FIXED(Values[Axis]));
                }

                PointerFrame(Connection, Cmd, ObjectId);

                WaylandSubmit(Connection, Cmd);
            }
        } break;

        default: {
        } break;
        }

        libinput_event_destroy(Event);
    }
}

static void
InputDirectoryChanged()
{
    char Buffer[4096];
    while (read(Wm->InputInotify, Buffer, sizeof(Buffer)) > 0)
        continue;

    InputScanDevices();
    InputDispatch();
}

static void
InputSetSuspended(bool Suspended)
{
    Wm->InputSuspended = Suspended;
    Pointer->Dirty = true;
    Keyboard->RepeatKey = 0;
    Keyboard->RepeatAt = 0;

    if (Suspended) {
        Pointer->ButtonsDown = 0;

        xkb_state_unref(Keyboard->State);
        Keyboard->State = xkb_state_new(Keyboard->Keymap);
        ASSERT_ALWAYS(Keyboard->State);

        Keyboard->PressedCount = 0;
        memset(Keyboard->Consumed, 0, sizeof(Keyboard->Consumed));
        KeyboardUpdateModifiers();
    }

    if (!Wm->Libinput)
        return;

    if (Suspended) {
        libinput_suspend(Wm->Libinput);
    } else {
        libinput_resume(Wm->Libinput);
        InputDispatch();
        InputScanDevices();
    }

    InputDispatch();
}

static void
InputSync()
{
    if (Wm->Lock.Active) {
        MenuClose();
        Wm->Overview.Open = false;
        DismissPopups(nullptr);
        LockSendLocked();
        Keyboard->RepeatKey = 0;
        Keyboard->RepeatAt = 0;
    }

    KeyboardSetFocus(KeyboardTarget());

    if (Pointer->Dirty || (Pointer->Focus && !WindowFromHandle(Pointer->Focus)))
        PointerRefresh(false);
}

static void
PointerSetCursor(connection* Connection, uint32_t ObjectId, uint32_t Serial, uint32_t WindowId, int32_t X,
                 int32_t Y)
{
    surface_window* Focus = WindowFromHandle(Pointer->Focus);
    if (!Focus || Focus->Connection != Connection)
        return;

    if (!WindowId) {
        PointerWriteCursor(0, 0, 0, true);
        return;
    }

    surface_window* Window = WindowFromObject(Connection, WindowId);
    if (Window->Kind != WindowKind_None && Window->Kind != WindowKind_Cursor) {
        WaylandError(Connection, ObjectId, POINTER_ERROR_ROLE, "surface already has a role");
        return;
    }

    if (Window->Kind == WindowKind_None)
        Window->Kind = WindowKind_Cursor;

    PointerWriteCursor(Window->Handle, X, Y, false);
}

static void
InputGetPointer(connection* Connection, uint32_t ObjectId, uint32_t Id)
{
    int32_t Version = WaylandVersion(Connection, ObjectId);
    if (!WaylandCreate(Connection, Id, Object_Pointer, Version, nullptr))
        return;

    surface_window* Focus = WindowFromHandle(Pointer->Focus);
    if (!Focus || Focus->Connection != Connection)
        return;

    uint32_t Serial = NextSerial();
    double X = Pointer->X - Pointer->OriginX;
    double Y = Pointer->Y - Pointer->OriginY;
    wayland_buffer* Cmd = &Wm->WaylandCmd;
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

    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, Id, KEYBOARD_KEYMAP, WIRE_UINT(KEYBOARD_KEYMAP_FORMAT_XKB_V1), WIRE_FD(Keyboard->KeymapFd),
                 WIRE_UINT(Keyboard->KeymapSize));

    if (Version >= KEYBOARD_REPEAT_INFO_SINCE)
        WAYLAND_PUSH(Cmd, Id, KEYBOARD_REPEAT_INFO, WIRE_INT(REPEAT_RATE), WIRE_INT(REPEAT_DELAY_MS));

    WaylandSubmit(Connection, Cmd);

    surface_window* Focus = WindowFromHandle(Keyboard->Focus);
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
    wayland_buffer* Cmd = &Wm->WaylandCmd;

    WAYLAND_PUSH(Cmd, ObjectId, INPUT_CAPABILITIES, WIRE_UINT(INPUT_CAPABILITY_POINTER | INPUT_CAPABILITY_KEYBOARD));

    if (Version >= INPUT_NAME_SINCE)
        WAYLAND_PUSH(Cmd, ObjectId, INPUT_NAME, WIRE_STRING("seat0"));

    WaylandSubmit(Connection, Cmd);
}

static int
OpenRestricted(const char* Path, int Flags, void* Data)
{
    int Fd = open(Path, Flags | O_CLOEXEC);

    return Fd < 0 ? -errno : Fd;
}

static void
CloseRestricted(int Fd, void* Data)
{
    IoUringClose(Fd);
}

static libinput_interface InputInterface{OpenRestricted, CloseRestricted};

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
    Keyboard->Keymap = xkb_keymap_new_from_names(Xkb, &Names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    ASSERT_ALWAYS(Keyboard->Keymap, "cannot compile the %s keymap", Names.layout);

    Keyboard->State = xkb_state_new(Keyboard->Keymap);
    ASSERT_ALWAYS(Keyboard->State);

    Keyboard->ModSuper = xkb_keymap_mod_get_index(Keyboard->Keymap, XKB_MOD_NAME_LOGO);
    Keyboard->ModAlt = xkb_keymap_mod_get_index(Keyboard->Keymap, XKB_MOD_NAME_ALT);
    Keyboard->ModCtrl = xkb_keymap_mod_get_index(Keyboard->Keymap, XKB_MOD_NAME_CTRL);
    Keyboard->ModShift = xkb_keymap_mod_get_index(Keyboard->Keymap, XKB_MOD_NAME_SHIFT);

    char* Text = xkb_keymap_get_as_string(Keyboard->Keymap, XKB_KEYMAP_FORMAT_TEXT_V1);
    ASSERT_ALWAYS(Text);
    Keyboard->KeymapSize = (uint32_t)strlen(Text) + 1;

    Keyboard->KeymapFd = memfd_create("nyla-wm-keymap", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    ASSERT_ALWAYS(Keyboard->KeymapFd >= 0);

    for (uint32_t Written = 0; Written < Keyboard->KeymapSize;) {
        ssize_t Size = write(Keyboard->KeymapFd, Text + Written, Keyboard->KeymapSize - Written);
        ASSERT_ALWAYS(Size > 0, "cannot write the keymap: %s", strerror(errno));
        Written += (uint32_t)Size;
    }

    MenuInit(&Wm->Menu, Xkb);

    int32_t Seals = F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL;
    ASSERT_ALWAYS(fcntl(Keyboard->KeymapFd, F_ADD_SEALS, Seals) == 0);

    if (Wm->Headless)
        return;

    Wm->Libinput = libinput_path_create_context(&InputInterface, nullptr);
    ASSERT_ALWAYS(Wm->Libinput);

    InputScanDevices();
    InputDispatch();

    uint32_t Keyboards = 0;
    for (uint32_t i = 0; i < COUNT(Wm->InputDevices); ++i) {
        libinput_device* Device = Wm->InputDevices[i].Device;
        if (Device && libinput_device_has_capability(Device, LIBINPUT_DEVICE_CAP_KEYBOARD))
            ++Keyboards;
    }

    ASSERT_ALWAYS(Keyboards, "cannot open a keyboard in %s; join the input group and log in again", INPUT_DIRECTORY);

    Wm->InputInotify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    ASSERT_ALWAYS(Wm->InputInotify >= 0);
    ASSERT_ALWAYS(inotify_add_watch(Wm->InputInotify, INPUT_DIRECTORY, IN_CREATE | IN_ATTRIB) >= 0);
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
    wayland_buffer* Cmd = &Wm->WaylandCmd;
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
    connection* Focus = SelectionWindowConnection(Keyboard->Focus);
    uint32_t Protocol = Kind == Selection_Clipboard ? SourceProtocol_Data : SourceProtocol_Primary;

    if (Focus && !Focus->Failed) {
        uint32_t DeviceKind = SelectionDeviceKinds[Protocol];
        for (uint32_t Id = 0; (Id = WaylandNextOf(Focus, DeviceKind, Id));)
            SelectionSendOffer(Focus, Id, Protocol, Kind);
    }

    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        connection* Connection = &Wm->Connections[i];
        if (!Connection->Used || Connection->Failed)
            continue;

        for (uint32_t Id = 0; (Id = WaylandNextOf(Connection, Object_ControlDevice, Id));)
            SelectionSendOffer(Connection, Id, SourceProtocol_Control, Kind);
    }
}

static void
SelectionReplace(uint32_t Kind, data_source* Source)
{
    selection* Selection = &Wm->Selections[Kind];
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
        Connection == SelectionWindowConnection(Keyboard->Focus) || Connection == SelectionWindowConnection(Pointer->Focus);
    bool BeforeLeave = Connection == Keyboard->LeftConnection && (int32_t)(Keyboard->LeftSerial - Serial) > 0;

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
    selection* Selection = &Wm->Selections[Source->Kind];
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

    for (uint32_t i = 0; i < COUNT(Wm->Sources) && !Source; ++i) {
        if (!Wm->Sources[i].Used)
            Source = &Wm->Sources[i];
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

    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, Source, DATA_SOURCE_CANCELLED);
    WaylandSubmit(Connection, Cmd);
}

static void
DataDeviceSetSelection(connection* Connection, uint32_t ObjectId, uint32_t Source, uint32_t Serial)
{
    SelectionSet(Connection, Selection_Clipboard, Source, Serial);
}

static void
PrimaryDeviceSetSelection(connection* Connection, uint32_t ObjectId, uint32_t Source, uint32_t Serial)
{
    SelectionSet(Connection, Selection_Primary, Source, Serial);
}

static void
ControlDeviceSet(connection* Connection, uint32_t Device, uint32_t Kind, uint32_t SourceId)
{
    data_source* Source = SourceId ? (data_source*)WaylandData(Connection, SourceId) : nullptr;
    if (Source && Source->Set) {
        WaylandError(Connection, Device, CONTROL_DEVICE_ERROR_USED_SOURCE, "source already used");
        return;
    }

    SelectionReplace(Kind, Source);
}

static void
ControlDeviceSetSelection(connection* Connection, uint32_t ObjectId, uint32_t Source)
{
    ControlDeviceSet(Connection, ObjectId, Selection_Clipboard, Source);
}

static void
ControlDeviceSetPrimary(connection* Connection, uint32_t ObjectId, uint32_t Source)
{
    ControlDeviceSet(Connection, ObjectId, Selection_Primary, Source);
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

    if (SelectionWindowConnection(Keyboard->Focus) == Connection)
        SelectionSendOffer(Connection, Id, Protocol, Kind);
}

static void
PrimaryOfferRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case PRIMARY_OFFER_RECEIVE: {
        char* Mime = WaylandString(Connection, M);
        int Fd = WaylandFd(Connection, M);
        if (!WaylandEndRequest(Connection, M)) {
            if (Fd >= 0)
                IoUringClose(Fd);

            return;
        }

        OfferReceive(Connection, M->Object, Mime, Fd);
    } break;

    case PRIMARY_OFFER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ControlOfferRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CONTROL_OFFER_RECEIVE: {
        char* Mime = WaylandString(Connection, M);
        int Fd = WaylandFd(Connection, M);
        if (!WaylandEndRequest(Connection, M)) {
            if (Fd >= 0)
                IoUringClose(Fd);

            return;
        }

        OfferReceive(Connection, M->Object, Mime, Fd);
    } break;

    case CONTROL_OFFER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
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
PrimarySourceRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case PRIMARY_SOURCE_OFFER: {
        char* Mime = WaylandString(Connection, M);
        if (WaylandEndRequest(Connection, M))
            SourceOffer(Connection, M->Object, Mime);
    } break;

    case PRIMARY_SOURCE_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroySource(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ControlSourceRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CONTROL_SOURCE_OFFER: {
        char* Mime = WaylandString(Connection, M);
        if (WaylandEndRequest(Connection, M))
            SourceOffer(Connection, M->Object, Mime);
    } break;

    case CONTROL_SOURCE_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroySource(Connection, M->Object);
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
PrimaryDeviceRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case PRIMARY_DEVICE_SET_SELECTION: {
        uint32_t Source = WaylandObjectOrNull(Connection, M, Object_PrimarySource);
        uint32_t Serial = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PrimaryDeviceSetSelection(Connection, M->Object, Source, Serial);
    } break;

    case PRIMARY_DEVICE_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ControlDeviceRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CONTROL_DEVICE_SET_SELECTION: {
        uint32_t Source = WaylandObjectOrNull(Connection, M, Object_ControlSource);
        if (WaylandEndRequest(Connection, M))
            ControlDeviceSetSelection(Connection, M->Object, Source);
    } break;

    case CONTROL_DEVICE_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case CONTROL_DEVICE_SET_PRIMARY_SELECTION: {
        if (!WaylandRequireVersion(Connection, M, 2))
            return;

        uint32_t Source = WaylandObjectOrNull(Connection, M, Object_ControlSource);
        if (WaylandEndRequest(Connection, M))
            ControlDeviceSetPrimary(Connection, M->Object, Source);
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

static void
PrimaryManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case PRIMARY_MANAGER_CREATE_SOURCE: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            SelectionCreateSource(Connection, M->Object, Id, SourceProtocol_Primary);
    } break;

    case PRIMARY_MANAGER_GET_DEVICE: {
        uint32_t Id = WaylandUint(Connection, M);
        WaylandObject(Connection, M, Object_Input);
        if (WaylandEndRequest(Connection, M))
            SelectionGetDevice(Connection, M->Object, Id, SourceProtocol_Primary);
    } break;

    case PRIMARY_MANAGER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ControlManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CONTROL_MANAGER_CREATE_DATA_SOURCE: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            SelectionCreateSource(Connection, M->Object, Id, SourceProtocol_Control);
    } break;

    case CONTROL_MANAGER_GET_DATA_DEVICE: {
        uint32_t Id = WaylandUint(Connection, M);
        WaylandObject(Connection, M, Object_Input);
        if (WaylandEndRequest(Connection, M))
            SelectionGetDevice(Connection, M->Object, Id, SourceProtocol_Control);
    } break;

    case CONTROL_MANAGER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ActivationTokenRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case ACTIVATION_TOKEN_SET_SERIAL: {
        WaylandUint(Connection, M);
        WaylandUint(Connection, M);
        WaylandEndRequest(Connection, M);
    } break;

    case ACTIVATION_TOKEN_SET_APP_ID: {
        WaylandString(Connection, M);
        WaylandEndRequest(Connection, M);
    } break;

    case ACTIVATION_TOKEN_SET_SURFACE: {
        WaylandUint(Connection, M);
        WaylandEndRequest(Connection, M);
    } break;

    case ACTIVATION_TOKEN_COMMIT: {
        if (!WaylandEndRequest(Connection, M))
            return;

        wayland_buffer* Cmd = &Wm->WaylandCmd;
        WAYLAND_PUSH(Cmd, M->Object, ACTIVATION_TOKEN_DONE, WIRE_STRING("nyla"));
        WaylandSubmit(Connection, Cmd);
    } break;

    case ACTIVATION_TOKEN_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ActivationManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case ACTIVATION_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case ACTIVATION_GET_ACTIVATION_TOKEN: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            WaylandCreate(Connection, Id, Object_ActivationToken, 1, nullptr);
    } break;

    case ACTIVATION_ACTIVATE: {
        WaylandString(Connection, M);
        uint32_t WindowId = WaylandObject(Connection, M, Object_Window);
        if (!WaylandEndRequest(Connection, M))
            return;

        client* Client = WindowClient(WindowFromObject(Connection, WindowId));
        if (Client && Client != ActiveClient()) {
            LayoutActivate(&Wm->Layout, ClientId(Client));
            LayoutChanged(false);
        }
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}
