static bool
PanelConfigure(surface_window* Window)
{
    uint32_t Anchor = Window->Panel.Anchor;
    bool Horizontal = (Anchor & 12) == 12;
    bool Vertical = (Anchor & 3) == 3;
    if ((!Window->Panel.Width && !Horizontal) || (!Window->Panel.Height && !Vertical)) {
        WaylandError(Window->Connection, Window->PanelId, PANEL_ERROR_INVALID_SIZE, "zero size without opposite anchors");
        return false;
    }

    int32_t Width = (int32_t)App->LogicalWidth - Window->Panel.Margin[1] - Window->Panel.Margin[3];
    int32_t Height = (int32_t)App->LogicalHeight - Window->Panel.Margin[0] - Window->Panel.Margin[2];
    Width = MIN(MAX(Width, 1), (int32_t)(Window->Panel.Width ? Window->Panel.Width : MAX_CONFIGURE_SIZE));
    Height = MIN(MAX(Height, 1), (int32_t)(Window->Panel.Height ? Window->Panel.Height : MAX_CONFIGURE_SIZE));
    Window->SubX = Anchor & 4 ? Window->Panel.Margin[3] : Anchor & 8 ? (int32_t)App->LogicalWidth - Width - Window->Panel.Margin[1] : ((int32_t)App->LogicalWidth - Width) / 2;
    Window->SubY = Anchor & 1 ? Window->Panel.Margin[0] : Anchor & 2 ? (int32_t)App->LogicalHeight - Height - Window->Panel.Margin[2] : ((int32_t)App->LogicalHeight - Height) / 2;
    App->LayoutDirty = true;

    if (Window->PanelSerial && Window->PanelConfiguredWidth == (uint32_t)Width && Window->PanelConfiguredHeight == (uint32_t)Height)
        return true;

    Window->PanelConfiguredWidth = (uint32_t)Width;
    Window->PanelConfiguredHeight = (uint32_t)Height;
    Window->PanelSerial = NextSerial();
    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, Window->PanelId, PANEL_CONFIGURE, WIRE_UINT(Window->PanelSerial), WIRE_UINT(Width),
                 WIRE_UINT(Height));
    WaylandSubmit(Window->Connection, Cmd);

    return true;
}

static bool
PanelCommit(surface_window* Window, bool HasBackbuffer)
{
    if (HasBackbuffer && !Window->PanelAck) {
        WaylandError(Window->Connection, Window->PanelId, PANEL_ERROR_INVALID_SURFACE_STATE, "buffer before configure acknowledgement");
        return false;
    }

    Window->PanelCommitted = true;
    Window->Panel = Window->PendingPanel;

    return PanelConfigure(Window);
}

static void
PanelSetSize(connection* Connection, uint32_t ObjectId, uint32_t Width, uint32_t Height)
{
    surface_window* Window = (surface_window*)WaylandData(Connection, ObjectId);
    if (!Window)
        return;

    if (Width > MAX_CONFIGURE_SIZE || Height > MAX_CONFIGURE_SIZE) {
        WaylandError(Connection, ObjectId, PANEL_ERROR_INVALID_SIZE, "size exceeds limit");
        return;
    }

    Window->PendingPanel.Width = Width;
    Window->PendingPanel.Height = Height;
}

static void
PanelSetAnchor(connection* Connection, uint32_t ObjectId, uint32_t Anchor)
{
    surface_window* Window = (surface_window*)WaylandData(Connection, ObjectId);
    if (!Window)
        return;

    if (Anchor & ~15u) {
        WaylandError(Connection, ObjectId, PANEL_ERROR_INVALID_ANCHOR, "invalid anchor");
        return;
    }

    Window->PendingPanel.Anchor = Anchor;
}

static void
PanelSetExclusiveZone(connection* Connection, uint32_t ObjectId, int32_t Zone)
{
    surface_window* Window = (surface_window*)WaylandData(Connection, ObjectId);
    if (Window)
        Window->PendingPanel.ExclusiveZone = Zone;
}

static void
PanelSetMargin(connection* Connection, uint32_t ObjectId, int32_t Top, int32_t Right, int32_t Bottom, int32_t Left)
{
    surface_window* Window = (surface_window*)WaylandData(Connection, ObjectId);
    if (!Window)
        return;

    int32_t Margins[] = {Top, Right, Bottom, Left};
    for (uint32_t i = 0; i < COUNT(Margins); ++i)
        Window->PendingPanel.Margin[i] = CLAMP(Margins[i], -MAX_CONFIGURE_SIZE, MAX_CONFIGURE_SIZE);
}

static void
PanelSetKeyboard(connection* Connection, uint32_t ObjectId, uint32_t Keyboard)
{
    surface_window* Window = (surface_window*)WaylandData(Connection, ObjectId);
    if (!Window)
        return;

    if (Keyboard > PANEL_KEYBOARD_EXCLUSIVE) {
        WaylandError(Connection, ObjectId, PANEL_ERROR_INVALID_KEYBOARD_INTERACTIVITY, "invalid keyboard interactivity");
        return;
    }

    Window->PendingPanel.Keyboard = Keyboard;
}

static void
PanelGetPopup(connection* Connection, uint32_t ObjectId, uint32_t PopupId)
{
    surface_window* Window = (surface_window*)WaylandData(Connection, ObjectId);
    popup* Popup = (popup*)WaylandData(Connection, PopupId);
    if (!Window || !Popup)
        return;

    if (Popup->Parent || !Popup->Window || Popup->Window->Mapped) {
        WaylandError(Connection, PopupId, WM_BASE_ERROR_INVALID_POPUP_PARENT, "popup already has a parent or is mapped");
        return;
    }

    Popup->Parent = Window;
}

static void
PanelAckConfigure(connection* Connection, uint32_t ObjectId, uint32_t Serial)
{
    surface_window* Window = (surface_window*)WaylandData(Connection, ObjectId);
    if (!Window)
        return;

    if (!Serial || !Window->PanelSerial || (int32_t)(Serial - Window->PanelSerial) > 0) {
        WaylandError(Connection, ObjectId, PANEL_ERROR_INVALID_SURFACE_STATE, "invalid configure serial");
        return;
    }

    Window->PanelAck = Serial;
}

static void
DestroyPanel(connection* Connection, uint32_t ObjectId)
{
    surface_window* Window = (surface_window*)WaylandData(Connection, ObjectId);
    WaylandRemove(Connection, ObjectId);
    if (!Window)
        return;

    Window->PanelId = 0;
    Window->Mapped = false;
    App->LayoutDirty = true;
}

static void
PanelManagerGetPanel(connection* Connection, uint32_t ObjectId, uint32_t Id, uint32_t WindowId,
                     uint32_t Screen, uint32_t Depth, const char* Namespace)
{
    surface_window* Window = WindowFromObject(Connection, WindowId);
    if (Window->Kind != WindowKind_None || Window->ShellId) {
        WaylandError(Connection, ObjectId, PANEL_MANAGER_ERROR_ROLE, "surface already has a role");
        return;
    }

    if (Depth > PANEL_LAYER_OVERLAY) {
        WaylandError(Connection, ObjectId, PANEL_MANAGER_ERROR_INVALID_LAYER, "invalid layer");
        return;
    }

    if (Window->Backbuffer || Window->Mapped) {
        WaylandError(Connection, ObjectId, PANEL_MANAGER_ERROR_ALREADY_CONSTRUCTED, "surface already has a buffer");
        return;
    }

    if (!WaylandCreate(Connection, Id, Object_Panel, 1, Window))
        return;

    Window->PanelId = (uint16_t)Id;
    Window->PendingPanel.Depth = Depth;
    Window->Kind = WindowKind_Panel;
}

static void
PanelRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case PANEL_SET_SIZE: {
        uint32_t Width = WaylandUint(Connection, M);
        uint32_t Height = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PanelSetSize(Connection, M->Object, Width, Height);
    } break;

    case PANEL_SET_ANCHOR: {
        uint32_t Anchor = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PanelSetAnchor(Connection, M->Object, Anchor);
    } break;

    case PANEL_SET_EXCLUSIVE_ZONE: {
        int32_t Zone = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PanelSetExclusiveZone(Connection, M->Object, Zone);
    } break;

    case PANEL_SET_MARGIN: {
        int32_t Top = WaylandInt(Connection, M);
        int32_t Right = WaylandInt(Connection, M);
        int32_t Bottom = WaylandInt(Connection, M);
        int32_t Left = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PanelSetMargin(Connection, M->Object, Top, Right, Bottom, Left);
    } break;

    case PANEL_SET_KEYBOARD_INTERACTIVITY: {
        uint32_t Keyboard = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PanelSetKeyboard(Connection, M->Object, Keyboard);
    } break;

    case PANEL_GET_POPUP: {
        uint32_t PopupId = WaylandObject(Connection, M, Object_Popup);
        if (WaylandEndRequest(Connection, M))
            PanelGetPopup(Connection, M->Object, PopupId);
    } break;

    case PANEL_ACK_CONFIGURE: {
        uint32_t Serial = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PanelAckConfigure(Connection, M->Object, Serial);
    } break;

    case PANEL_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyPanel(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
PanelManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case PANEL_MANAGER_GET_LAYER_SURFACE: {
        uint32_t Id = WaylandUint(Connection, M);
        uint32_t WindowId = WaylandObject(Connection, M, Object_Window);
        uint32_t Screen = WaylandObjectOrNull(Connection, M, Object_Screen);
        uint32_t Depth = WaylandUint(Connection, M);
        char* Namespace = WaylandString(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PanelManagerGetPanel(Connection, M->Object, Id, WindowId, Screen, Depth, Namespace);
    } break;

    case PANEL_MANAGER_DESTROY: {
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
