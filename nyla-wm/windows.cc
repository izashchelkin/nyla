static void
RemoveCallbacks(connection* Connection, uint16_t* Ids, uint32_t Count)
{
    for (uint32_t i = 0; i < Count; ++i)
        WaylandRemove(Connection, Ids[i]);
}

static void
SendFrameDone(surface_window* Window, uint32_t Time)
{
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    connection* Connection = Window->Connection;
    for (uint32_t i = 0; i < Window->FrameCount; ++i) {
        uint32_t Id = Window->Frames[i];
        WAYLAND_PUSH(Cmd, Id, CALLBACK_DONE, WIRE_UINT(Time));
        WaylandSubmit(Connection, Cmd);
        WaylandRemove(Connection, Id);
    }

    Window->FrameCount = 0;
}

static void
SendPresented(surface_window* Window, uint32_t Content, uint64_t Ns, uint32_t Frame)
{
    uint64_t Seconds = Ns / 1000000000ull;
    uint32_t Refresh = Wm->Screen.Refresh ? (uint32_t)(1000000000000ull / Wm->Screen.Refresh) : 0;
    uint32_t Flags = Wm->Headless ? 0
                                     : FEEDBACK_KIND_VSYNC | FEEDBACK_KIND_HW_CLOCK | FEEDBACK_KIND_HW_COMPLETION;
    connection* Connection = Window->Connection;
    uint8_t Kept = 0;
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    for (uint32_t i = 0; i < Window->FeedbackCount; ++i) {
        uint32_t Id = Window->Feedbacks[i];
        uint32_t Committed = (uint32_t)(uintptr_t)WaylandData(Connection, Id);
        if ((int32_t)(Committed - Content) > 0) {
            Window->Feedbacks[Kept++] = (uint16_t)Id;
            continue;
        }

        if (Committed == Content) {
            for (uint32_t Screen = 0; (Screen = WaylandNextOf(Connection, Object_Screen, Screen));) {
                WAYLAND_PUSH(Cmd, Id, FEEDBACK_SYNC_OUTPUT, WIRE_UINT(Screen));
                WaylandSubmit(Connection, Cmd);
            }

            WAYLAND_PUSH(Cmd, Id, FEEDBACK_PRESENTED, WIRE_UINT((uint32_t)(Seconds >> 32)),
                         WIRE_UINT((uint32_t)Seconds), WIRE_UINT((uint32_t)(Ns % 1000000000ull)),
                         WIRE_UINT(Refresh), WIRE_UINT(0), WIRE_UINT(Frame), WIRE_UINT(Flags));
        } else {
            WAYLAND_PUSH(Cmd, Id, FEEDBACK_DISCARDED);
        }

        WaylandSubmit(Connection, Cmd);
        WaylandRemove(Connection, Id);
    }

    Window->FeedbackCount = Kept;
}

static void
CommitCallbacks(surface_window* Window, uint32_t Content)
{
    connection* Connection = Window->Connection;
    if (Window->FrameCount + Window->PendingFrameCount > MAX_FRAME_CALLBACKS)
        SendFrameDone(Window, (uint32_t)GetMonoTimeMillis());

    if (Window->FeedbackCount + Window->PendingFeedbackCount > MAX_FRAME_CALLBACKS)
        SendPresented(Window, Content + 1, 0, 0);

    for (uint32_t i = 0; i < Window->PendingFrameCount; ++i)
        Window->Frames[Window->FrameCount++] = Window->PendingFrames[i];

    for (uint32_t i = 0; i < Window->PendingFeedbackCount; ++i) {
        uint16_t Id = Window->PendingFeedbacks[i];
        WaylandSetData(Connection, Id, (void*)(uintptr_t)Content);
        Window->Feedbacks[Window->FeedbackCount++] = Id;
    }

    Window->PendingFrameCount = 0;
    Window->PendingFeedbackCount = 0;
}

static void
WindowAttach(connection* Connection, uint32_t ObjectId, uint32_t BackbufferId, int32_t X, int32_t Y)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    Window->PendingAttach = true;
    Window->PendingBackbuffer = (backbuffer*)WaylandData(Connection, BackbufferId);
}

static rect
DamageRect(int32_t X, int32_t Y, int32_t Width, int32_t Height)
{
    if (Width <= 0 || Height <= 0)
        return rect{};

    int64_t X0 = CLAMP((int64_t)X, (int64_t)0, (int64_t)MAX_CONFIGURE_SIZE);
    int64_t Y0 = CLAMP((int64_t)Y, (int64_t)0, (int64_t)MAX_CONFIGURE_SIZE);
    int64_t X1 = CLAMP((int64_t)X + Width, (int64_t)0, (int64_t)MAX_CONFIGURE_SIZE);
    int64_t Y1 = CLAMP((int64_t)Y + Height, (int64_t)0, (int64_t)MAX_CONFIGURE_SIZE);
    if (X1 <= X0 || Y1 <= Y0)
        return rect{};

    return rect{(int32_t)X0, (int32_t)Y0, (uint32_t)(X1 - X0), (uint32_t)(Y1 - Y0)};
}

static void
WindowDamage(connection* Connection, uint32_t ObjectId, int32_t X, int32_t Y, int32_t Width, int32_t Height)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    Window->PendingWindowDamage = RectUnion(Window->PendingWindowDamage, DamageRect(X, Y, Width, Height));
}

static void
WindowDamageBackbuffer(connection* Connection, uint32_t ObjectId, int32_t X, int32_t Y, int32_t Width, int32_t Height)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    Window->PendingBackbufferDamage = RectUnion(Window->PendingBackbufferDamage, DamageRect(X, Y, Width, Height));
}

static rect
WindowCommitDamage(surface_window* Window, bool Resized)
{
    rect Full{0, 0, Window->Width, Window->Height};
    if (Resized)
        return Full;

    rect Damage = Window->PendingBackbufferDamage;
    rect Scaled = Window->PendingWindowDamage;

    if (!RectEmpty(Scaled)) {
        bool Direct = !Window->PendingSourceSet && Window->PendingDestWidth <= 0;
        if (!Direct)
            return Full;

        int32_t Scale = MAX(Window->PendingScale, 1);
        Scaled = rect{Scaled.X * Scale, Scaled.Y * Scale, Scaled.Width * (uint32_t)Scale, Scaled.Height * (uint32_t)Scale};
        Damage = RectUnion(Damage, Scaled);
    }

    return RectClip(Damage, Window->Width, Window->Height);
}

static void
WindowFrame(connection* Connection, uint32_t ObjectId, uint32_t Id)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    if (Window->PendingFrameCount == MAX_FRAME_CALLBACKS) {
        WaylandNoMemory(Connection);
        return;
    }

    if (WaylandCreate(Connection, Id, Object_Callback, 1, nullptr))
        Window->PendingFrames[Window->PendingFrameCount++] = (uint16_t)Id;
}

static void
CopyRegion(surface_region* Target, region* Source)
{
    Target->Set = Source != nullptr;
    Target->RectCount = Source ? Source->RectCount : 0;
    if (Source)
        memcpy(Target->Rects, Source->Rects, Source->RectCount * sizeof(region_rect));
}

static void
WindowSetInputRegion(connection* Connection, uint32_t ObjectId, uint32_t Region)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    CopyRegion(&Window->PendingInput, (region*)WaylandData(Connection, Region));
    Window->InputPending = true;
}

static void
WindowSetOpaqueRegion(connection* Connection, uint32_t ObjectId, uint32_t Region)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    CopyRegion(&Window->PendingOpaque, (region*)WaylandData(Connection, Region));
    Window->OpaquePending = true;
}

static uint32_t
SortEdges(int64_t* Edges, uint32_t Count)
{
    for (uint32_t i = 1; i < Count; ++i) {
        int64_t Edge = Edges[i];
        uint32_t At = i;
        for (; At > 0 && Edges[At - 1] > Edge; --At)
            Edges[At] = Edges[At - 1];

        Edges[At] = Edge;
    }

    uint32_t Kept = 0;
    for (uint32_t i = 0; i < Count; ++i) {
        if (!Kept || Edges[Kept - 1] != Edges[i])
            Edges[Kept++] = Edges[i];
    }

    return Kept;
}

static bool
RegionCovers(surface_region* Region, uint32_t Width, uint32_t Height)
{
    if (!Region->Set || !Width || !Height)
        return false;

    int64_t Xs[2 * MAX_REGION_RECTS + 2];
    int64_t Ys[2 * MAX_REGION_RECTS + 2];
    uint32_t XCount = 0;
    uint32_t YCount = 0;
    Xs[XCount++] = 0;
    Xs[XCount++] = Width;
    Ys[YCount++] = 0;
    Ys[YCount++] = Height;

    for (uint32_t i = 0; i < Region->RectCount; ++i) {
        rect Rect = Region->Rects[i].Rect;
        Xs[XCount++] = CLAMP((int64_t)Rect.X, (int64_t)0, (int64_t)Width);
        Xs[XCount++] = CLAMP((int64_t)Rect.X + Rect.Width, (int64_t)0, (int64_t)Width);
        Ys[YCount++] = CLAMP((int64_t)Rect.Y, (int64_t)0, (int64_t)Height);
        Ys[YCount++] = CLAMP((int64_t)Rect.Y + Rect.Height, (int64_t)0, (int64_t)Height);
    }

    XCount = SortEdges(Xs, XCount);
    YCount = SortEdges(Ys, YCount);

    for (uint32_t i = 0; i + 1 < XCount; ++i) {
        for (uint32_t j = 0; j + 1 < YCount; ++j) {
            bool Inside = false;
            for (uint32_t k = 0; k < Region->RectCount; ++k) {
                region_rect* Item = &Region->Rects[k];
                rect Rect = Item->Rect;
                if (Xs[i] >= Rect.X && Ys[j] >= Rect.Y && Xs[i] < (int64_t)Rect.X + Rect.Width &&
                    Ys[j] < (int64_t)Rect.Y + Rect.Height)
                    Inside = !Item->Subtract;
            }

            if (!Inside)
                return false;
        }
    }

    return true;
}

static bool
WindowAcceptsInput(surface_window* Window, double X, double Y)
{
    surface_region* Input = &Window->Input;
    if (!Input->Set)
        return true;

    bool Inside = false;
    for (uint32_t i = 0; i < Input->RectCount; ++i) {
        region_rect* Item = &Input->Rects[i];
        rect Rect = Item->Rect;
        if (X >= Rect.X && Y >= Rect.Y && X < (double)Rect.X + Rect.Width && Y < (double)Rect.Y + Rect.Height)
            Inside = !Item->Subtract;
    }

    return Inside;
}

static void
WindowSetBackbufferScale(connection* Connection, uint32_t ObjectId, int32_t Scale)
{
    if (Scale < 1) {
        WaylandError(Connection, ObjectId, WINDOW_ERROR_INVALID_SCALE, "invalid scale %d", Scale);
        return;
    }

    WindowFromObject(Connection, ObjectId)->PendingScale = Scale;
}

static void
ClientUnsetParent(client* Client)
{
    for (uint32_t i = 0; i < MAX_CLIENTS; ++i) {
        client* Child = &Wm->Clients[i];
        if (Child->Handle && Child->Parent == Client->Handle)
            Child->Parent = Client->Parent;
    }

    Client->Parent = 0;
}

static void
UnmapClient(client* Client)
{
    Client->Fullscreen = false;
    ClientUnsetParent(Client);
    LayoutLeave(Client);

    Client->Configured          = false;
    Client->ConfiguredWidth     = 0;
    Client->ConfiguredHeight    = 0;
    Client->ConfiguredActivated = false;
    Client->ConfiguredZoomed    = false;
    Client->ConfiguredSuspended = false;
}

static void
DetachPopupsOf(surface_window* Parent)
{
    for (uint32_t i = 0; i < MAX_POPUPS; ++i) {
        popup* Popup = &Wm->Popups[i];
        if (!Popup->Handle || Popup->Parent != Parent)
            continue;

        wayland_buffer* Cmd = &Wm->WaylandCmd;
        WAYLAND_PUSH(Cmd, Popup->Id, POPUP_POPUP_DONE);
        WaylandSubmit(Popup->Connection, Cmd);
        Popup->Parent = nullptr;
        Wm->RenderDirty = true;
    }
}

static void
SendPopupConfigure(popup* Popup)
{
    rect Rect = Popup->Rect;
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, Popup->Id, POPUP_CONFIGURE, WIRE_INT(Rect.X), WIRE_INT(Rect.Y), WIRE_INT((int32_t)Rect.Width),
                 WIRE_INT((int32_t)Rect.Height));

    Popup->Window->ConfigureSerial = NextSerial();
    WAYLAND_PUSH(Cmd, Popup->Window->ShellId, SHELL_CONFIGURE, WIRE_UINT(Popup->Window->ConfigureSerial));
    WaylandSubmit(Popup->Connection, Cmd);
}

static void
WindowSendInitialConfigure(surface_window* Window)
{
    if (Window->Client)
        LayoutEnter(ClientFromId(Window->Client));

    if (Window->Popup)
        SendPopupConfigure(&Wm->Popups[Window->Popup - 1]);
}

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

    int32_t Width = (int32_t)Wm->LogicalWidth - Window->Panel.Margin[1] - Window->Panel.Margin[3];
    int32_t Height = (int32_t)Wm->LogicalHeight - Window->Panel.Margin[0] - Window->Panel.Margin[2];
    Width = MIN(MAX(Width, 1), (int32_t)(Window->Panel.Width ? Window->Panel.Width : MAX_CONFIGURE_SIZE));
    Height = MIN(MAX(Height, 1), (int32_t)(Window->Panel.Height ? Window->Panel.Height : MAX_CONFIGURE_SIZE));
    Window->SubX = Anchor & 4 ? Window->Panel.Margin[3] : Anchor & 8 ? (int32_t)Wm->LogicalWidth - Width - Window->Panel.Margin[1] : ((int32_t)Wm->LogicalWidth - Width) / 2;
    Window->SubY = Anchor & 1 ? Window->Panel.Margin[0] : Anchor & 2 ? (int32_t)Wm->LogicalHeight - Height - Window->Panel.Margin[2] : ((int32_t)Wm->LogicalHeight - Height) / 2;
    Wm->LayoutDirty = true;

    if (Window->PanelSerial && Window->PanelConfiguredWidth == (uint32_t)Width && Window->PanelConfiguredHeight == (uint32_t)Height)
        return true;

    Window->PanelConfiguredWidth = (uint32_t)Width;
    Window->PanelConfiguredHeight = (uint32_t)Height;
    Window->PanelSerial = NextSerial();
    wayland_buffer* Cmd = &Wm->WaylandCmd;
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

static bool
LockCommit(surface_window* Window, backbuffer* Backbuffer)
{
    if (!Window->LockAck) {
        WaylandError(Window->Connection, Window->LockId, LOCK_WINDOW_ERROR_COMMIT_BEFORE_FIRST_ACK,
                               "commit before the first configure acknowledgement");
        return false;
    }

    if (!Window->PendingAttach)
        return true;

    if (!Backbuffer) {
        WaylandError(Window->Connection, Window->LockId, LOCK_WINDOW_ERROR_NULL_BUFFER, "null buffer");
        return false;
    }

    int32_t Scale = MAX(Window->PendingScale, 1);
    uint32_t Width = Window->PendingDestWidth > 0 ? (uint32_t)Window->PendingDestWidth : Backbuffer->Width / Scale;
    uint32_t Height = Window->PendingDestHeight > 0 ? (uint32_t)Window->PendingDestHeight : Backbuffer->Height / Scale;
    if (Width != Window->LockAckWidth || Height != Window->LockAckHeight) {
        WaylandError(Window->Connection, Window->LockId, LOCK_WINDOW_ERROR_DIMENSIONS_MISMATCH,
                               "buffer %ux%u does not match the configured %ux%u", Width, Height,
                               Window->LockAckWidth, Window->LockAckHeight);
        return false;
    }

    return true;
}

static bool
WindowHidden(surface_window* Window)
{
    while (Window->Kind == WindowKind_Child && Window->Parent)
        Window = Window->Parent;

    if (!Window->Client || Wm->LayoutDirty)
        return false;

    return Wm->Lock.Serial || (!Wm->Overview.Open && !LayoutClient(&Wm->Layout, Window->Client)->Visible);
}

static void
WindowCommit(connection* Connection, uint32_t ObjectId)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    backbuffer* Backbuffer = Window->PendingBackbuffer;

    if (Window->ShellId && !Window->ConfigureAcked && Window->PendingAttach && Backbuffer) {
        WaylandError(Connection, Window->ShellId, SHELL_ERROR_UNCONFIGURED_BUFFER,
                               "buffer attached before configure");
        return;
    }

    if (Window->PanelId && !PanelCommit(Window, Window->PendingAttach && Backbuffer))
        return;

    if (Window->LockId && !LockCommit(Window, Backbuffer))
        return;

    SyncCommitApply(Window);

    bool WasMapped = Window->Mapped;
    bool Unmapped = false;

    if (Window->PendingAttach) {
        Window->PendingAttach = false;
        Window->PendingBackbuffer = nullptr;

        if (Window->Backbuffer && Window->Backbuffer != Backbuffer)
            RetireBackbuffer(Window->Backbuffer);

        Window->Backbuffer = Backbuffer;

        if (Backbuffer) {
            bool Resized = !Window->Mapped || Window->Width != Backbuffer->Width || Window->Height != Backbuffer->Height;
            Window->BackbufferPool = Backbuffer->Pool->Handle;
            Window->Offset = Backbuffer->Offset;
            Window->Width = Backbuffer->Width;
            Window->Height = Backbuffer->Height;
            Window->Stride = Backbuffer->Stride;
            Window->BackbufferOpaque = Backbuffer->Format == SHM_FORMAT_XRGB8888 || Backbuffer->Format == DRM_FORMAT_XRGB8888;
            Window->Mapped = true;
            ++Window->Content;
            Window->Damage[Window->Content % DAMAGE_HISTORY] = WindowCommitDamage(Window, Resized);
        } else {
            Unmapped = Window->Mapped;
            Window->Mapped = false;
            Window->BackbufferPool = 0;
        }
    }

    Window->PendingWindowDamage = rect{};
    Window->PendingBackbufferDamage = rect{};

    if (Window->InputPending) {
            Window->Input = Window->PendingInput;
        Window->PendingInput = surface_region{};
        Window->InputPending = false;
    }

    Window->Scale = Window->PendingScale;
    Window->Geometry = Window->PendingGeometry;
    Window->SourceSet = Window->PendingSourceSet;
    memcpy(Window->Source, Window->PendingSource, sizeof(Window->Source));
    Window->DestWidth = Window->PendingDestWidth;
    Window->DestHeight = Window->PendingDestHeight;

    bool OpaqueChanged = Window->OpaquePending;
    if (Window->OpaquePending) {
        Window->OpaqueRegion = Window->PendingOpaque;
        Window->PendingOpaque = surface_region{};
        Window->OpaquePending = false;
    }

    uint32_t Width = 0;
    uint32_t Height = 0;
    WindowLogicalSize(Window, &Width, &Height);
    if (OpaqueChanged || Width != Window->OpaqueWidth || Height != Window->OpaqueHeight) {
        Window->OpaqueCovers = RegionCovers(&Window->OpaqueRegion, Width, Height);
        Window->OpaqueWidth = Width;
        Window->OpaqueHeight = Height;
    }

    bool Opaque = Window->Mapped && (Window->BackbufferOpaque || Window->OpaqueCovers);
    if (Opaque != (bool)Window->Opaque && Window->Mapped) {
        ++Window->Content;
        Window->Damage[Window->Content % DAMAGE_HISTORY] = rect{0, 0, Window->Width, Window->Height};
    }

    Window->Opaque = Opaque;

    if (!WasMapped || !Window->Mapped || !WindowHidden(Window))
        Wm->RenderDirty = true;

    CommitCallbacks(Window, Window->Content);

    if (!WasMapped && Window->Mapped) {
        wayland_buffer* Cmd = &Wm->WaylandCmd;
        for (uint32_t Screen = 0; (Screen = WaylandNextOf(Connection, Object_Screen, Screen));) {
            WAYLAND_PUSH(Cmd, ObjectId, WINDOW_ENTER, WIRE_UINT(Screen));
            WaylandSubmit(Connection, Cmd);
        }
    }

    if (Unmapped && Window->PanelId) {
        uint32_t Depth = Window->Panel.Depth;
        Window->PendingPanel = panel_properties{};
        Window->PendingPanel.Depth = Depth;
        Window->Panel = Window->PendingPanel;
        Window->PanelSerial = 0;
        Window->PanelAck = 0;
        Window->PanelCommitted = false;
        DetachPopupsOf(Window);
    }

    if (!Window->ShellId)
        return;

    if (Unmapped) {
        if (Window->Client)
            UnmapClient(ClientFromId(Window->Client));

        Window->ConfigureAcked = false;
        Window->InitialCommitDone = false;
        return;
    }

    if (Window->InitialCommitDone)
        return;

    if (!Window->Client && !Window->Popup)
        return;

    Window->InitialCommitDone = true;
    WindowSendInitialConfigure(Window);
}

static void
WindowCommitImported(connection* Connection, uint32_t ObjectId)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    backbuffer* Backbuffer = Window->PendingAttach ? Window->PendingBackbuffer : nullptr;
    if (Backbuffer && Backbuffer->Pool->Kind == BackbufferPoolKind_Dmabuf && !Backbuffer->Pool->Imported) {
        Connection->ImportWindow = ObjectId;
        return;
    }

    WindowCommit(Connection, ObjectId);
}

static void
DestroyWindow(connection* Connection, uint32_t ObjectId)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    WaylandRemove(Connection, ObjectId);

    if (Window->PanelId)
        WaylandSetData(Connection, Window->PanelId, nullptr);

    if (Window->LockId)
        WaylandSetData(Connection, Window->LockId, nullptr);

    if (Wm->Lock.Window == Window)
        Wm->Lock.Window = nullptr;

    if (Window->Client) {
        client* Client = ClientFromId(Window->Client);
        UnmapClient(Client);
        Client->Window = nullptr;
    }

    if (Window->Popup)
        Wm->Popups[Window->Popup - 1].Window = nullptr;

    if (Window->ShellId)
        WaylandSetData(Connection, Window->ShellId, nullptr);

    if (Window->ChildId)
        WaylandSetData(Connection, Window->ChildId, nullptr);

    if (Window->ViewportId)
        WaylandSetData(Connection, Window->ViewportId, nullptr);

    if (Window->SyncId)
        WaylandSetData(Connection, Window->SyncId, nullptr);

    SyncPointClear(&Window->PendingAcquire);
    SyncPointClear(&Window->PendingRelease);

    for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
        surface_window* Child = &Wm->Windows[i];
        if (!Child->Handle || Child->Parent != Window)
            continue;

        Child->Parent = nullptr;
    }

    DetachPopupsOf(Window);

    if (Window->Backbuffer)
        RetireBackbuffer(Window->Backbuffer);

    RemoveCallbacks(Connection, Window->PendingFrames, Window->PendingFrameCount);
    RemoveCallbacks(Connection, Window->Frames, Window->FrameCount);
    RemoveCallbacks(Connection, Window->PendingFeedbacks, Window->PendingFeedbackCount);
    RemoveCallbacks(Connection, Window->Feedbacks, Window->FeedbackCount);

    window_render Render = Window->Render;
    *Window = surface_window{};
    Window->Render = Render;
    Wm->LayoutDirty = true;
}

static void
RegionAppend(connection* Connection, uint32_t ObjectId, int32_t X, int32_t Y, int32_t Width, int32_t Height,
             bool Subtract)
{
    if (Width <= 0 || Height <= 0)
        return;

    region* Region = (region*)WaylandData(Connection, ObjectId);
    if (Region->RectCount == MAX_REGION_RECTS) {
        WaylandNoMemory(Connection);
        return;
    }

    Region->Rects[Region->RectCount++] = region_rect{rect{X, Y, (uint32_t)Width, (uint32_t)Height}, Subtract};
}

static void
DestroyRegion(connection* Connection, uint32_t ObjectId)
{
    region* Region = (region*)WaylandData(Connection, ObjectId);
    WaylandRemove(Connection, ObjectId);
    *Region = region{};
}

static void
CompositorCreateWindow(connection* Connection, uint32_t ObjectId, uint32_t Id)
{
    uint32_t Slot = 0;
    while (Slot < Wm->WindowsCount && Wm->Windows[Slot].Handle)
        ++Slot;

    if (Slot == MAX_WINDOWS) {
        WaylandNoMemory(Connection);
        return;
    }

    surface_window* Window = &Wm->Windows[Slot];

    if (!WaylandCreate(Connection, Id, Object_Window, WaylandVersion(Connection, ObjectId), Window))
        return;

    Wm->WindowsCount = MAX(Wm->WindowsCount, Slot + 1);
    Window->Handle            = MakeHandle(NextGeneration(), Slot);
    Window->Connection        = Connection;
    Window->Id                = (uint16_t)Id;
    Window->Scale             = 1;
    Window->DestWidth         = -1;
    Window->DestHeight        = -1;
    Window->PendingScale      = 1;
    Window->PendingDestWidth  = -1;
    Window->PendingDestHeight = -1;
}

static void
CompositorCreateRegion(connection* Connection, uint32_t ObjectId, uint32_t Id)
{
    region* Data = nullptr;
    for (uint32_t i = 0; i < COUNT(Wm->Regions) && !Data; ++i) {
        if (!Wm->Regions[i].Used)
            Data = &Wm->Regions[i];
    }

    if (!Data) {
        WaylandNoMemory(Connection);
        return;
    }

    if (!WaylandCreate(Connection, Id, Object_Region, 1, Data))
        return;

    *Data = region{};
    Data->Used = true;
}

static void
ChildSetPosition(connection* Connection, uint32_t ObjectId, int32_t X, int32_t Y)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    if (!Window)
        return;

    Window->SubX = X;
    Window->SubY = Y;
    Wm->RenderDirty = true;
}

static uint32_t
ChildStack(surface_window* Parent, surface_window* Skip, surface_window** Stack)
{
    uint32_t Count = 0;
    Stack[Count++] = Parent;

    for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
        surface_window* Child = &Wm->Windows[i];
        if (!Child->Handle || Child == Skip || Child->Parent != Parent || !Child->ChildId)
            continue;

        int32_t Z = Child->SubZ;
        uint32_t At = Count;
        while (At > 0 && (Stack[At - 1] == Parent ? 0 : Stack[At - 1]->SubZ) > Z) {
            Stack[At] = Stack[At - 1];
            --At;
        }

        Stack[At] = Child;
        ++Count;
    }

    return Count;
}

static void
ChildPlace(connection* Connection, uint32_t ObjectId, uint32_t SiblingId, bool Above)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    surface_window* Sibling = WindowFromObject(Connection, SiblingId);
    if (!Window || !Window->Parent)
        return;

    surface_window* Parent = Window->Parent;
    if (!Sibling || Sibling == Window || (Sibling != Parent && (Sibling->Parent != Parent || !Sibling->ChildId))) {
        WaylandError(Connection, ObjectId, CHILD_ERROR_BAD_SURFACE, "sibling is not the parent or a sibling");
        return;
    }

    surface_window* Stack[MAX_WINDOWS + 1];
    uint32_t Count = ChildStack(Parent, Window, Stack);
    uint32_t At = 0;
    while (Stack[At] != Sibling)
        ++At;

    At += Above ? 1 : 0;
    for (uint32_t i = Count; i > At; --i)
        Stack[i] = Stack[i - 1];

    Stack[At] = Window;
    ++Count;

    uint32_t Base = 0;
    while (Stack[Base] != Parent)
        ++Base;

    for (uint32_t i = 0; i < Count; ++i) {
        int32_t Z = (int32_t)i - (int32_t)Base;
        if (Stack[i] != Parent)
            Stack[i]->SubZ = Z;
    }

    Wm->RenderDirty = true;
}

static void
DestroyChild(connection* Connection, uint32_t ObjectId)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    WaylandRemove(Connection, ObjectId);
    if (!Window)
        return;

    Window->ChildId = 0;
    Window->Parent = nullptr;
    Wm->RenderDirty = true;
}

static bool
WindowIsAncestor(surface_window* Ancestor, surface_window* Window)
{
    for (surface_window* At = Window; At; At = At->Parent) {
        if (At == Ancestor)
            return true;
    }

    return false;
}

static void
ChildManagerGetChild(connection* Connection, uint32_t ObjectId, uint32_t Id, uint32_t WindowId,
                           uint32_t ParentId)
{
    surface_window* Window = WindowFromObject(Connection, WindowId);
    surface_window* Parent = WindowFromObject(Connection, ParentId);

    if (Window->ChildId || (Window->Kind && Window->Kind != WindowKind_Child)) {
        WaylandError(Connection, ObjectId, CHILD_MANAGER_ERROR_BAD_SURFACE, "surface already has a role");
        return;
    }

    if (WindowIsAncestor(Window, Parent)) {
        WaylandError(Connection, ObjectId, CHILD_MANAGER_ERROR_BAD_SURFACE, "invalid parent");
        return;
    }

    if (!WaylandCreate(Connection, Id, Object_Child, 1, Window))
        return;

    surface_window* Stack[MAX_WINDOWS + 1];
    uint32_t Count = ChildStack(Parent, Window, Stack);
    int32_t Top = Stack[Count - 1] == Parent ? 0 : Stack[Count - 1]->SubZ;

    Window->Kind = WindowKind_Child;
    Window->ChildId = (uint16_t)Id;
    Window->Parent = Parent;
    Window->SubX = 0;
    Window->SubY = 0;
    Window->SubZ = MAX(Top, 0) + 1;
    Wm->RenderDirty = true;
}

static void
ViewportSetSource(connection* Connection, uint32_t ObjectId, double X, double Y, double Width,
                  double Height)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    if (!Window) {
        WaylandError(Connection, ObjectId, VIEWPORT_ERROR_NO_SURFACE, "surface destroyed");
        return;
    }

    float Unset = -1;
    float Source[4] = {(float)X, (float)Y,
                       (float)Width, (float)Height};

    if (Source[0] == Unset && Source[1] == Unset && Source[2] == Unset && Source[3] == Unset) {
        Window->PendingSourceSet = false;
        return;
    }

    if (Source[0] < 0 || Source[1] < 0 || Source[2] <= 0 || Source[3] <= 0) {
        WaylandError(Connection, ObjectId, VIEWPORT_ERROR_BAD_VALUE, "invalid source rectangle");
        return;
    }

    Window->PendingSourceSet = true;
    memcpy(Window->PendingSource, Source, sizeof(Source));
}

static void
ViewportSetDestination(connection* Connection, uint32_t ObjectId, int32_t Width, int32_t Height)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    if (!Window) {
        WaylandError(Connection, ObjectId, VIEWPORT_ERROR_NO_SURFACE, "surface destroyed");
        return;
    }

    if (Width == -1 && Height == -1) {
        Window->PendingDestWidth = -1;
        Window->PendingDestHeight = -1;
        return;
    }

    if (Width <= 0 || Height <= 0) {
        WaylandError(Connection, ObjectId, VIEWPORT_ERROR_BAD_VALUE, "invalid destination size");
        return;
    }

    Window->PendingDestWidth = Width;
    Window->PendingDestHeight = Height;
}

static void
DestroyViewport(connection* Connection, uint32_t ObjectId)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    WaylandRemove(Connection, ObjectId);
    if (!Window)
        return;

    Window->ViewportId = 0;
    Window->PendingSourceSet = false;
    Window->PendingDestWidth = -1;
    Window->PendingDestHeight = -1;
}

static void
ViewporterGetViewport(connection* Connection, uint32_t ObjectId, uint32_t Id, uint32_t WindowId)
{
    surface_window* Window = WindowFromObject(Connection, WindowId);
    if (Window->ViewportId) {
        WaylandError(Connection, ObjectId, VIEWPORTER_ERROR_VIEWPORT_EXISTS, "surface already has a viewport");
        return;
    }

    if (!WaylandCreate(Connection, Id, Object_Viewport, 1, Window))
        return;

    Window->ViewportId = (uint16_t)Id;
}

static void
PresentationFeedback(connection* Connection, uint32_t ObjectId, uint32_t WindowId, uint32_t Id)
{
    surface_window* Window = WindowFromObject(Connection, WindowId);
    if (Window->PendingFeedbackCount == MAX_FRAME_CALLBACKS) {
        WaylandNoMemory(Connection);
        return;
    }

    if (WaylandCreate(Connection, Id, Object_Feedback, 1, nullptr))
        Window->PendingFeedbacks[Window->PendingFeedbackCount++] = (uint16_t)Id;
}

static void
BindPresentation(connection* Connection, uint32_t ObjectId)
{
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, ObjectId, PRESENTATION_CLOCK_ID, WIRE_UINT(CLOCK_MONOTONIC));
    WaylandSubmit(Connection, Cmd);
}

static void
SendClientConfigure(client* Client, uint32_t Width, uint32_t Height, bool Activated, bool Zoomed, bool Suspended)
{
    surface_window* Window = Client->Window;
    if (!Window || !Window->ShellId)
        return;

    uint32_t States[8];
    uint32_t StatesCount = 0;

    if (Activated)
        States[StatesCount++] = CLIENT_STATE_ACTIVATED;

    if (Client->Fullscreen)
        States[StatesCount++] = CLIENT_STATE_FULLSCREEN;

    if (Suspended)
        States[StatesCount++] = CLIENT_STATE_SUSPENDED;

    if (Zoomed) {
        States[StatesCount++] = CLIENT_STATE_MAXIMIZED;
    } else if (WaylandVersion(Client->Connection, Client->Id) >= CLIENT_STATE_TILED_SINCE) {
        States[StatesCount++] = CLIENT_STATE_TILED_LEFT;
        States[StatesCount++] = CLIENT_STATE_TILED_RIGHT;
        States[StatesCount++] = CLIENT_STATE_TILED_TOP;
        States[StatesCount++] = CLIENT_STATE_TILED_BOTTOM;
    } else {
        States[StatesCount++] = CLIENT_STATE_MAXIMIZED;
    }

    wayland_buffer* Cmd = &Wm->WaylandCmd;
    if (Client->DecorationId)
        WAYLAND_PUSH(Cmd, Client->DecorationId, DECORATION_CONFIGURE, WIRE_UINT(DECORATION_MODE_SERVER_SIDE));

    WAYLAND_PUSH(Cmd, Client->Id, CLIENT_CONFIGURE, WIRE_INT((int32_t)Width), WIRE_INT((int32_t)Height),
                 WIRE_ARRAY(States, StatesCount * sizeof(States[0])));

    Window->ConfigureSerial = NextSerial();
    WAYLAND_PUSH(Cmd, Window->ShellId, SHELL_CONFIGURE, WIRE_UINT(Window->ConfigureSerial));
    WaylandSubmit(Client->Connection, Cmd);

    Client->Configured          = true;
    Client->ConfiguredWidth     = Width;
    Client->ConfiguredHeight    = Height;
    Client->ConfiguredActivated = Activated;
    Client->ConfiguredZoomed    = Zoomed;
    Client->ConfiguredSuspended = Suspended;
}

static void
ClientClose(client* Client)
{
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, Client->Id, CLIENT_CLOSE);
    WaylandSubmit(Client->Connection, Cmd);
}

static void
ResendClientConfigure(client* Client)
{
    if (!Client->Configured)
        return;

    SendClientConfigure(Client, Client->ConfiguredWidth, Client->ConfiguredHeight, Client->ConfiguredActivated,
                        Client->ConfiguredZoomed, Client->ConfiguredSuspended);
}

static void
ApplyLayout()
{
    if (!Wm->LayoutDirty)
        return;

    layout* Layout = &Wm->Layout;

    for (uint16_t Id = 1; Id <= MAX_CLIENTS; ++Id) {
        layout_client* Slot = LayoutClient(Layout, Id);
        if (!Slot->Used)
            continue;

        client* Client = ClientFromId(Id);
        Slot->MaxWidth = Client->MaxWidth;
        Slot->MaxHeight = Client->MaxHeight;
    }

    rect Monitor{0, 0, Wm->LogicalWidth, Wm->LogicalHeight};
    for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
        surface_window* Window = &Wm->Windows[i];
        if (!Window->Mapped || Window->Kind != WindowKind_Panel || Window->Panel.ExclusiveZone <= 0)
            continue;

        uint32_t Anchor = Window->Panel.Anchor;
        int32_t Side = (Anchor & 3) == 1 ? 0 : (Anchor & 3) == 2 ? 2 : (Anchor & 12) == 4 ? 3 : (Anchor & 12) == 8 ? 1 : -1;
        if (Side < 0)
            continue;

        uint32_t Amount = (uint32_t)MAX((int64_t)Window->Panel.ExclusiveZone + Window->Panel.Margin[Side], (int64_t)0);
        bool Vertical = Side == 0 || Side == 2;
        Amount = MIN(Amount, (Vertical ? Monitor.Height : Monitor.Width) - 1);
        if (Vertical) {
            Monitor.Height -= Amount;
            if (!Side)
                Monitor.Y += (int32_t)Amount;
        } else {
            Monitor.Width -= Amount;
            if (Side == 3)
                Monitor.X += (int32_t)Amount;
        }
    }

    LayoutSetMonitor(Layout, Monitor, BAR_HEIGHT);
    LayoutArrange(Layout);
    if (Wm->Overview.Open)
        OverviewArrange();

    client_stack* Active = LayoutActiveStack(Layout);

    for (uint16_t Id = 1; Id <= MAX_CLIENTS; ++Id) {
        layout_client* Slot = LayoutClient(Layout, Id);
        if (!Slot->Used)
            continue;

        client* Client = ClientFromId(Id);
        bool InActiveStack = StackFind(Active, Id) >= 0;
        bool Activated = InActiveStack && Active->ActiveClient == Id;
        uint32_t Width = Client->ConfiguredWidth;
        uint32_t Height = Client->ConfiguredHeight;
        bool Zoomed = Client->ConfiguredZoomed;
        bool Hidden = (!Slot->Visible && !Wm->Overview.Open) || Wm->Lock.Serial;
        bool Suspended = Hidden && Client->Window->Mapped &&
                         WaylandVersion(Client->Connection, Client->Id) >= CLIENT_STATE_SUSPENDED_SINCE;

        if (InActiveStack && (Slot->Visible || !Width)) {
            rect Content = LayoutContentRect(Slot);
            Width = Content.Width;
            Height = Content.Height;
            Zoomed = Slot->Zoomed;
        }

        bool Same = Client->Configured && Width == Client->ConfiguredWidth && Height == Client->ConfiguredHeight &&
                    Activated == Client->ConfiguredActivated && Zoomed == Client->ConfiguredZoomed &&
                    Suspended == Client->ConfiguredSuspended;
        if (!Same)
            SendClientConfigure(Client, Width, Height, Activated, Zoomed, Suspended);
    }

    Wm->LayoutDirty = false;
    Wm->RenderDirty = true;
}

static void
DetachClient(client* Client)
{
    connection* Connection = Client->Connection;
    ClientUnsetParent(Client);
    LayoutLeave(Client);

    if (Client->DecorationId)
        WaylandSetData(Connection, Client->DecorationId, nullptr);

    if (Client->Window)
        Client->Window->Client = 0;

    *Client = client{};
}

static void
DetachPopup(popup* Popup)
{
    if (Popup->Window)
        Popup->Window->Popup = 0;

    *Popup = popup{};
    Wm->RenderDirty = true;
}

static void
ClientSetParent(connection* Connection, uint32_t ObjectId, uint32_t ParentId)
{
    client* Client = (client*)WaylandData(Connection, ObjectId);
    if (!Client)
        return;

    client* Parent = ParentId ? (client*)WaylandData(Connection, ParentId) : nullptr;
    for (client* Ancestor = Parent; Ancestor; Ancestor = ClientFromHandle(Ancestor->Parent)) {
        if (Ancestor == Client) {
            WaylandError(Connection, ObjectId, CLIENT_ERROR_INVALID_PARENT, "parent is a descendant");
            return;
        }
    }

    bool Mapped = Parent && Parent->Window && Parent->Window->Mapped;
    Client->Parent = Mapped ? Parent->Handle : 0;
}

static void
ClientSetTitle(connection* Connection, uint32_t ObjectId, const char* Title)
{
    client* Client = (client*)WaylandData(Connection, ObjectId);
    if (!Client)
        return;

    snprintf(Client->Title, sizeof(Client->Title), "%s", Title);

    if (LayoutActiveStack(&Wm->Layout)->ActiveClient == ClientId(Client))
        Wm->RenderDirty = true;
}

static void
ClientSetAppId(connection* Connection, uint32_t ObjectId, const char* AppId)
{
    client* Client = (client*)WaylandData(Connection, ObjectId);
    if (!Client)
        return;

    snprintf(Client->AppId, sizeof(Client->AppId), "%s", AppId);
}

static void
ClientSetMaxSize(connection* Connection, uint32_t ObjectId, int32_t Width, int32_t Height)
{
    client* Client = (client*)WaylandData(Connection, ObjectId);
    if (!Client)
        return;

    if (Width < 0 || Height < 0) {
        WaylandError(Connection, ObjectId, CLIENT_ERROR_INVALID_SIZE, "negative max size");
        return;
    }

    Client->MaxWidth = (uint32_t)Width;
    Client->MaxHeight = (uint32_t)Height;
    Wm->LayoutDirty = true;
}

static void
ClientSetMinSize(connection* Connection, uint32_t ObjectId, int32_t Width, int32_t Height)
{
    if (Width < 0 || Height < 0)
        WaylandError(Connection, ObjectId, CLIENT_ERROR_INVALID_SIZE, "negative min size");
}

static void
ClientRequestState(connection* Connection, uint32_t ObjectId)
{
    client* Client = (client*)WaylandData(Connection, ObjectId);
    if (Client)
        ResendClientConfigure(Client);
}

static void
ClientSetFullscreenState(connection* Connection, uint32_t ObjectId, bool Fullscreen)
{
    client* Client = (client*)WaylandData(Connection, ObjectId);
    if (!Client)
        return;

    Client->Fullscreen = Fullscreen;
    ResendClientConfigure(Client);
}

static void
DestroyClient(connection* Connection, uint32_t ObjectId)
{
    client* Client = (client*)WaylandData(Connection, ObjectId);
    WaylandRemove(Connection, ObjectId);
    if (Client)
        DetachClient(Client);
}

static rect
PlacePopup(popup_placement* PopupPlacement)
{
    int32_t X = PopupPlacement->Anchor.X;
    int32_t Y = PopupPlacement->Anchor.Y;
    int32_t AnchorW = (int32_t)PopupPlacement->Anchor.Width;
    int32_t AnchorH = (int32_t)PopupPlacement->Anchor.Height;
    int32_t Width = PopupPlacement->Width;
    int32_t Height = PopupPlacement->Height;

    switch (PopupPlacement->AnchorEdge) {
    case POPUP_ANCHOR_TOP:
    case POPUP_ANCHOR_BOTTOM:
    case POPUP_ANCHOR_NONE: {
        X += AnchorW / 2;
    } break;

    case POPUP_ANCHOR_RIGHT:
    case POPUP_ANCHOR_TOP_RIGHT:
    case POPUP_ANCHOR_BOTTOM_RIGHT: {
        X += AnchorW;
    } break;

    default: {
    } break;
    }

    switch (PopupPlacement->AnchorEdge) {
    case POPUP_ANCHOR_LEFT:
    case POPUP_ANCHOR_RIGHT:
    case POPUP_ANCHOR_NONE: {
        Y += AnchorH / 2;
    } break;

    case POPUP_ANCHOR_BOTTOM:
    case POPUP_ANCHOR_BOTTOM_LEFT:
    case POPUP_ANCHOR_BOTTOM_RIGHT: {
        Y += AnchorH;
    } break;

    default: {
    } break;
    }

    switch (PopupPlacement->Gravity) {
    case POPUP_ANCHOR_TOP:
    case POPUP_ANCHOR_BOTTOM:
    case POPUP_ANCHOR_NONE: {
        X -= Width / 2;
    } break;

    case POPUP_ANCHOR_LEFT:
    case POPUP_ANCHOR_TOP_LEFT:
    case POPUP_ANCHOR_BOTTOM_LEFT: {
        X -= Width;
    } break;

    default: {
    } break;
    }

    switch (PopupPlacement->Gravity) {
    case POPUP_ANCHOR_LEFT:
    case POPUP_ANCHOR_RIGHT:
    case POPUP_ANCHOR_NONE: {
        Y -= Height / 2;
    } break;

    case POPUP_ANCHOR_TOP:
    case POPUP_ANCHOR_TOP_LEFT:
    case POPUP_ANCHOR_TOP_RIGHT: {
        Y -= Height;
    } break;

    default: {
    } break;
    }

    return rect{X + PopupPlacement->OffsetX, Y + PopupPlacement->OffsetY, (uint32_t)Width, (uint32_t)Height};
}

static void
PopupGrab(connection* Connection, uint32_t ObjectId, uint32_t InputId, uint32_t Serial)
{
    popup* Popup = (popup*)WaylandData(Connection, ObjectId);
    if (Popup)
        Popup->GrabOrder = ++Wm->PopupGrabOrder;
}

static void
PopupReposition(connection* Connection, uint32_t ObjectId, uint32_t PopupPlacementId, uint32_t Token)
{
    popup* Popup = (popup*)WaylandData(Connection, ObjectId);
    if (!Popup || !Popup->Window)
        return;

    Wm->RenderDirty = true;
    Popup->Rect = PlacePopup((popup_placement*)WaylandData(Connection, PopupPlacementId));

    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, ObjectId, POPUP_REPOSITIONED, WIRE_UINT(Token));
    WaylandSubmit(Connection, Cmd);
    SendPopupConfigure(Popup);
}

static void
DestroyPopup(connection* Connection, uint32_t ObjectId)
{
    popup* Popup = (popup*)WaylandData(Connection, ObjectId);
    WaylandRemove(Connection, ObjectId);
    if (Popup)
        DetachPopup(Popup);
}

static void
ShellGetClient(connection* Connection, uint32_t ObjectId, uint32_t Id)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    if (!Window) {
        WaylandError(Connection, ObjectId, SHELL_ERROR_DEFUNCT_ROLE_OBJECT, "surface destroyed");
        return;
    }

    if (Window->Kind != WindowKind_None) {
        WaylandError(Connection, ObjectId, SHELL_ERROR_ALREADY_CONSTRUCTED, "surface already has a role");
        return;
    }

    client* Client = nullptr;
    for (uint32_t i = 0; i < MAX_CLIENTS && !Client; ++i) {
        if (!Wm->Clients[i].Handle)
            Client = &Wm->Clients[i];
    }

    if (!Client) {
        WaylandNoMemory(Connection);
        return;
    }

    if (!WaylandCreate(Connection, Id, Object_Client, WaylandVersion(Connection, ObjectId), Client))
        return;

    *Client = client{};
    Client->Handle = MakeHandle(NextGeneration(), (uint32_t)(Client - Wm->Clients));
    Client->Window = Window;
    Client->Connection = Connection;
    Client->Id = (uint16_t)Id;
    Window->Kind = WindowKind_Client;
    Window->Client = ClientId(Client);

    if (WaylandVersion(Connection, Id) >= CLIENT_WM_CAPABILITIES_SINCE) {
        uint32_t Fullscreen = CLIENT_CAPABILITY_FULLSCREEN;
        wayland_buffer* Cmd = &Wm->WaylandCmd;
        WAYLAND_PUSH(Cmd, Id, CLIENT_WM_CAPABILITIES, WIRE_ARRAY(&Fullscreen, sizeof(Fullscreen)));
        WaylandSubmit(Connection, Cmd);
    }
}

static void
ShellGetPopup(connection* Connection, uint32_t ObjectId, uint32_t Id, uint32_t ParentId,
                   uint32_t PopupPlacementId)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    if (!Window) {
        WaylandError(Connection, ObjectId, SHELL_ERROR_DEFUNCT_ROLE_OBJECT, "surface destroyed");
        return;
    }

    if (Window->Kind != WindowKind_None) {
        WaylandError(Connection, ObjectId, SHELL_ERROR_ALREADY_CONSTRUCTED, "surface already has a role");
        return;
    }

    popup_placement* PopupPlacement = (popup_placement*)WaylandData(Connection, PopupPlacementId);
    if (PopupPlacement->Width <= 0 || PopupPlacement->Height <= 0 || !PopupPlacement->Anchor.Width ||
        !PopupPlacement->Anchor.Height) {
        WaylandError(Connection, ObjectId, WM_BASE_ERROR_INVALID_POSITIONER, "incomplete positioner");
        return;
    }

    popup* Popup = nullptr;
    for (uint32_t i = 0; i < MAX_POPUPS && !Popup; ++i) {
        if (!Wm->Popups[i].Handle)
            Popup = &Wm->Popups[i];
    }

    if (!Popup) {
        WaylandNoMemory(Connection);
        return;
    }

    if (!WaylandCreate(Connection, Id, Object_Popup, WaylandVersion(Connection, ObjectId), Popup))
        return;

    surface_window* Parent = ParentId ? WindowFromObject(Connection, ParentId) : nullptr;

    *Popup = popup{};
    Popup->Handle = MakeHandle(NextGeneration(), (uint32_t)(Popup - Wm->Popups));
    Popup->Window = Window;
    Popup->Connection = Connection;
    Popup->Id = (uint16_t)Id;
    Popup->Parent = Parent;
    Popup->Rect = PlacePopup(PopupPlacement);
    Window->Kind = WindowKind_Popup;
    Window->Popup = (uint16_t)(Popup - Wm->Popups + 1);
}

static void
ShellSetWindowGeometry(connection* Connection, uint32_t ObjectId, int32_t X, int32_t Y, int32_t Width,
                            int32_t Height)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    if (!Window)
        return;

    if (Width <= 0 || Height <= 0) {
        WaylandError(Connection, ObjectId, SHELL_ERROR_INVALID_SIZE, "invalid window geometry");
        return;
    }

    Window->PendingGeometry = rect{X, Y, (uint32_t)Width, (uint32_t)Height};
}

static void
ShellAckConfigure(connection* Connection, uint32_t ObjectId, uint32_t Serial)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    if (!Window)
        return;

    if (!Window->ConfigureSerial || (int32_t)(Serial - Window->ConfigureSerial) > 0) {
        WaylandError(Connection, ObjectId, SHELL_ERROR_INVALID_SERIAL, "invalid configure serial %u", Serial);
        return;
    }

    Window->ConfigureAcked = true;
}

static void
DestroyShell(connection* Connection, uint32_t ObjectId)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    WaylandRemove(Connection, ObjectId);
    if (!Window)
        return;

    Window->ShellId = 0;
    Window->ConfigureAcked = false;
    Window->InitialCommitDone = false;
}

static popup_placement*
PopupPlacementFromObject(connection* Connection, uint32_t ObjectId)
{
    return (popup_placement*)WaylandData(Connection, ObjectId);
}

static void
PopupPlacementSetSize(connection* Connection, uint32_t ObjectId, int32_t Width, int32_t Height)
{
    if (Width <= 0 || Height <= 0) {
        WaylandError(Connection, ObjectId, POPUP_PLACEMENT_ERROR_INVALID_INPUT, "invalid size");
        return;
    }

    PopupPlacementFromObject(Connection, ObjectId)->Width = Width;
    PopupPlacementFromObject(Connection, ObjectId)->Height = Height;
}

static void
PopupPlacementSetAnchorRect(connection* Connection, uint32_t ObjectId, int32_t X, int32_t Y, int32_t Width,
                        int32_t Height)
{
    if (Width < 0 || Height < 0) {
        WaylandError(Connection, ObjectId, POPUP_PLACEMENT_ERROR_INVALID_INPUT, "invalid anchor rect");
        return;
    }

    PopupPlacementFromObject(Connection, ObjectId)->Anchor = rect{X, Y, (uint32_t)MAX(Width, 1), (uint32_t)MAX(Height, 1)};
}

static void
PopupPlacementSetAnchor(connection* Connection, uint32_t ObjectId, uint32_t Anchor)
{
    if (Anchor > POPUP_ANCHOR_BOTTOM_RIGHT) {
        WaylandError(Connection, ObjectId, POPUP_PLACEMENT_ERROR_INVALID_INPUT, "invalid anchor");
        return;
    }

    PopupPlacementFromObject(Connection, ObjectId)->AnchorEdge = Anchor;
}

static void
PopupPlacementSetGravity(connection* Connection, uint32_t ObjectId, uint32_t Gravity)
{
    if (Gravity > POPUP_ANCHOR_BOTTOM_RIGHT) {
        WaylandError(Connection, ObjectId, POPUP_PLACEMENT_ERROR_INVALID_INPUT, "invalid gravity");
        return;
    }

    PopupPlacementFromObject(Connection, ObjectId)->Gravity = Gravity;
}

static void
PopupPlacementSetOffset(connection* Connection, uint32_t ObjectId, int32_t X, int32_t Y)
{
    PopupPlacementFromObject(Connection, ObjectId)->OffsetX = X;
    PopupPlacementFromObject(Connection, ObjectId)->OffsetY = Y;
}

static void
DestroyPopupPlacement(connection* Connection, uint32_t ObjectId)
{
    popup_placement* PopupPlacement = PopupPlacementFromObject(Connection, ObjectId);
    WaylandRemove(Connection, ObjectId);
    *PopupPlacement = popup_placement{};
}

static void
WmBaseCreatePopupPlacement(connection* Connection, uint32_t ObjectId, uint32_t Id)
{
    popup_placement* PopupPlacement = nullptr;
    for (uint32_t i = 0; i < COUNT(Wm->PopupPlacements) && !PopupPlacement; ++i) {
        if (!Wm->PopupPlacements[i].Used)
            PopupPlacement = &Wm->PopupPlacements[i];
    }

    if (!PopupPlacement) {
        WaylandNoMemory(Connection);
        return;
    }

    if (!WaylandCreate(Connection, Id, Object_PopupPlacement, WaylandVersion(Connection, ObjectId), PopupPlacement))
        return;

    *PopupPlacement = popup_placement{};
    PopupPlacement->Used = true;
}

static void
WmBaseGetShell(connection* Connection, uint32_t ObjectId, uint32_t Id, uint32_t WindowId)
{
    surface_window* Window = WindowFromObject(Connection, WindowId);

    if (Window->ShellId || Window->Kind != WindowKind_None) {
        WaylandError(Connection, ObjectId, WM_BASE_ERROR_ROLE, "surface already has a role");
        return;
    }

    if (Window->Mapped || Window->Backbuffer) {
        WaylandError(Connection, ObjectId, SHELL_ERROR_UNCONFIGURED_BUFFER, "surface already has a buffer");
        return;
    }

    if (!WaylandCreate(Connection, Id, Object_Shell, WaylandVersion(Connection, ObjectId), Window))
        return;

    Window->ShellId = (uint16_t)Id;
}

static void
DecorationSetMode(connection* Connection, uint32_t ObjectId, uint32_t Mode)
{
    client* Client = (client*)WaylandData(Connection, ObjectId);
    if (Client)
        ResendClientConfigure(Client);
}

static void
DecorationUnsetMode(connection* Connection, uint32_t ObjectId)
{
    DecorationSetMode(Connection, ObjectId, DECORATION_MODE_SERVER_SIDE);
}

static void
DestroyDecoration(connection* Connection, uint32_t ObjectId)
{
    client* Client = (client*)WaylandData(Connection, ObjectId);
    WaylandRemove(Connection, ObjectId);
    if (Client)
        Client->DecorationId = 0;
}

static void
DecorationManagerGetClientDecoration(connection* Connection, uint32_t ObjectId, uint32_t Id,
                                       uint32_t ClientId)
{
    client* Client = (client*)WaylandData(Connection, ClientId);

    if (Client && Client->DecorationId) {
        WaylandError(Connection, ObjectId, DECORATION_ERROR_ALREADY_CONSTRUCTED,
                               "decoration already exists");
        return;
    }

    if (!WaylandCreate(Connection, Id, Object_Decoration, 1, Client))
        return;

    if (!Client)
        return;

    Client->DecorationId = (uint16_t)Id;
    ResendClientConfigure(Client);
}

static void
ServerDecorationManagerCreate(connection* Connection, uint32_t ObjectId, uint32_t Id, uint32_t Window)
{
    if (!WaylandCreate(Connection, Id, Object_KdeDecoration, 1, nullptr))
        return;

    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, Id, KDE_DECORATION_MODE, WIRE_UINT(KDE_DECORATION_MODE_SERVER));
    WaylandSubmit(Connection, Cmd);
}

static void
BindServerDecorationManager(connection* Connection, uint32_t ObjectId)
{
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, ObjectId, KDE_DECORATION_MANAGER_DEFAULT_MODE, WIRE_UINT(KDE_DECORATION_MODE_SERVER));
    WaylandSubmit(Connection, Cmd);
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
    Wm->LayoutDirty = true;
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
LockConfigure(surface_window* Window)
{
    if (Window->LockSerial && Window->LockWidth == Wm->LogicalWidth &&
        Window->LockHeight == Wm->LogicalHeight)
        return;

    Window->LockWidth = Wm->LogicalWidth;
    Window->LockHeight = Wm->LogicalHeight;
    Window->LockSerial = NextSerial();
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, Window->LockId, LOCK_WINDOW_CONFIGURE, WIRE_UINT(Window->LockSerial),
                 WIRE_UINT(Window->LockWidth), WIRE_UINT(Window->LockHeight));
    WaylandSubmit(Window->Connection, Cmd);
}

static void
LockWindowAckConfigure(connection* Connection, uint32_t ObjectId, uint32_t Serial)
{
    surface_window* Window = (surface_window*)WaylandData(Connection, ObjectId);
    if (!Window)
        return;

    if (!Serial || !Window->LockSerial || (int32_t)(Serial - Window->LockSerial) > 0 ||
        (int32_t)(Serial - Window->LockAck) <= 0) {
        WaylandError(Connection, ObjectId, LOCK_WINDOW_ERROR_INVALID_SERIAL, "invalid configure serial");
        return;
    }

    Window->LockAck = Serial;
    Window->LockAckWidth = Window->LockWidth;
    Window->LockAckHeight = Window->LockHeight;
}

static void
DestroyLockWindow(connection* Connection, uint32_t ObjectId)
{
    surface_window* Window = (surface_window*)WaylandData(Connection, ObjectId);
    WaylandRemove(Connection, ObjectId);
    if (!Window)
        return;

    if (Wm->Lock.Window == Window)
        Wm->Lock.Window = nullptr;

    Window->LockId = 0;
    Window->Mapped = false;
    Wm->RenderDirty = true;
    Pointer->Dirty = true;
}

static bool
IsCurrentLock(connection* Connection, uint32_t Id)
{
    return Wm->Lock.Connection == Connection && Wm->Lock.Id == Id;
}

static void
LockGetWindow(connection* Connection, uint32_t ObjectId, uint32_t Id, uint32_t WindowId,
               uint32_t Screen)
{
    surface_window* Window = WindowFromObject(Connection, WindowId);
    bool Current = IsCurrentLock(Connection, ObjectId);

    if (Current && Window->Kind != WindowKind_None) {
        WaylandError(Connection, ObjectId, LOCK_ERROR_ROLE, "surface already has a role");
        return;
    }

    if (Current && (Window->Backbuffer || Window->Mapped)) {
        WaylandError(Connection, ObjectId, LOCK_ERROR_ALREADY_CONSTRUCTED, "surface already has a buffer");
        return;
    }

    if (Current && Wm->Lock.Window) {
        WaylandError(Connection, ObjectId, LOCK_ERROR_DUPLICATE_OUTPUT, "output already has a lock surface");
        return;
    }

    if (!WaylandCreate(Connection, Id, Object_LockWindow, 1, Window))
        return;

    if (!Current)
        return;

    Window->LockId = (uint16_t)Id;
    Window->Kind = WindowKind_Lock;
    Wm->Lock.Window = Window;
    LockConfigure(Window);
}

static void
LockEnd()
{
    Wm->Lock.Active = false;
    Wm->Lock.Sent = false;
    Wm->Lock.Serial = 0;
    Wm->LayoutDirty = true;
    Wm->RenderDirty = true;
    Pointer->Dirty = true;
    LOG("nyla-wm: session unlocked");
}

static void
DestroyLock(connection* Connection, uint32_t ObjectId)
{
    WaylandRemove(Connection, ObjectId);
    if (!IsCurrentLock(Connection, ObjectId))
        return;

    Wm->Lock.Id = 0;
    Wm->Lock.Connection = nullptr;
    Wm->Lock.Sent = false;
    if (Wm->Lock.Window) {
        WaylandSetData(Connection, Wm->Lock.Window->LockId, nullptr);
        Wm->Lock.Window->LockId = 0;
        Wm->Lock.Window->Mapped = false;
        Wm->RenderDirty = true;
        Wm->Lock.Window = nullptr;
    }

    if (Wm->Lock.Cancelled && !Wm->Lock.Replacement) {
        LockEnd();
        return;
    }

    LOG("nyla-wm: lock client is gone; the session stays locked, press a key to start nyla-lock again");
}

static void
LockRequestDestroy(connection* Connection, uint32_t ObjectId)
{
    if (IsCurrentLock(Connection, ObjectId) && Wm->Lock.Sent) {
        WaylandError(Connection, ObjectId, LOCK_ERROR_INVALID_DESTROY, "destroy after locked; unlock instead");
        return;
    }

    if (IsCurrentLock(Connection, ObjectId))
        Wm->Lock.Cancelled = true;

    DestroyLock(Connection, ObjectId);
}

static void
LockUnlockAndDestroy(connection* Connection, uint32_t ObjectId)
{
    if (IsCurrentLock(Connection, ObjectId) && !Wm->Lock.Sent) {
        WaylandError(Connection, ObjectId, LOCK_ERROR_INVALID_UNLOCK, "unlock before locked");
        return;
    }

    if (IsCurrentLock(Connection, ObjectId)) {
        Wm->Lock.Id = 0;
        Wm->Lock.Connection = nullptr;
        LockEnd();
    }

    WaylandRemove(Connection, ObjectId);
}

static void
LockManagerLock(connection* Connection, uint32_t ObjectId, uint32_t Id)
{
    if (!WaylandCreate(Connection, Id, Object_Lock, 1, nullptr))
        return;

    if (Wm->Lock.Id) {
        wayland_buffer* Cmd = &Wm->WaylandCmd;
        WAYLAND_PUSH(Cmd, Id, LOCK_FINISHED);
        WaylandSubmit(Connection, Cmd);
        return;
    }

    Wm->Lock.Id = (uint16_t)Id;
    Wm->Lock.Connection = Connection;
    Wm->Lock.Sent = false;
    Wm->Lock.Cancelled = false;
    Wm->Lock.Replacement = Wm->Lock.Active;

    if (Wm->Lock.Active)
        return;

    Wm->Lock.Active = true;
    Wm->Lock.Serial = ++Wm->Lock.Count;
    Wm->LayoutDirty = true;
    Wm->RenderDirty = true;
    Pointer->Dirty = true;
    LOG("nyla-wm: session locked");
}

static void
LockSendLocked()
{
    session_lock* Lock = &Wm->Lock;
    if (!Lock->Id || Lock->Sent || !Lock->Serial || Lock->Shown != Lock->Serial)
        return;

    Lock->Sent = true;
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, Lock->Id, LOCK_LOCKED);
    WaylandSubmit(Lock->Connection, Cmd);
}

static bool
WindowInLock(surface_window* Window)
{
    for (uint32_t i = 0; Window && i < MAX_WINDOWS; ++i) {
        if (Window->Kind == WindowKind_Lock)
            return Window->LockId && Window == Wm->Lock.Window;

        Window = Window->Parent;
    }

    return false;
}

static int32_t
ScreenSubpixel()
{
    switch (Wm->Screen.Subpixel) {
    case KMS_SUBPIXEL_HORIZONTAL_BGR: {
        return SCREEN_SUBPIXEL_HORIZONTAL_BGR;
    } break;

    case KMS_SUBPIXEL_VERTICAL_RGB: {
        return SCREEN_SUBPIXEL_VERTICAL_RGB;
    } break;

    case KMS_SUBPIXEL_VERTICAL_BGR: {
        return SCREEN_SUBPIXEL_VERTICAL_BGR;
    } break;

    case KMS_SUBPIXEL_NONE: {
        return SCREEN_SUBPIXEL_NONE;
    } break;

    default: {
    } break;
    }

    return SCREEN_SUBPIXEL_HORIZONTAL_RGB;
}

static void
SendScreenState(connection* Connection, uint32_t ObjectId)
{
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, ObjectId, SCREEN_GEOMETRY, WIRE_INT(0), WIRE_INT(0), WIRE_INT((int32_t)Wm->Screen.MmWidth),
                 WIRE_INT((int32_t)Wm->Screen.MmHeight), WIRE_INT(ScreenSubpixel()), WIRE_STRING("nyla"),
                 WIRE_STRING("nyla-wm"), WIRE_INT(SCREEN_TRANSFORM_NORMAL));
    WAYLAND_PUSH(Cmd, ObjectId, SCREEN_MODE, WIRE_UINT(SCREEN_MODE_CURRENT | SCREEN_MODE_PREFERRED),
                 WIRE_INT((int32_t)Wm->Screen.Width), WIRE_INT((int32_t)Wm->Screen.Height),
                 WIRE_INT((int32_t)Wm->Screen.Refresh));

    if (WaylandVersion(Connection, ObjectId) >= SCREEN_SCALE_SINCE)
        WAYLAND_PUSH(Cmd, ObjectId, SCREEN_SCALE, WIRE_INT((int32_t)((ScreenScale(&Wm->Screen) + 119) / 120)));

    if (WaylandVersion(Connection, ObjectId) >= SCREEN_DONE_SINCE)
        WAYLAND_PUSH(Cmd, ObjectId, SCREEN_DONE);

    WaylandSubmit(Connection, Cmd);
}

static void
BindScreen(connection* Connection, uint32_t Id)
{
    uint32_t Version = WaylandVersion(Connection, Id);
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    if (Version >= SCREEN_NAME_SINCE) {
        WAYLAND_PUSH(Cmd, Id, SCREEN_NAME, WIRE_STRING("OUT-1"));
        WAYLAND_PUSH(Cmd, Id, SCREEN_DESCRIPTION, WIRE_STRING("nyla-wm"));
    }

    WaylandSubmit(Connection, Cmd);
    SendScreenState(Connection, Id);

    for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
        surface_window* Window = &Wm->Windows[i];
        if (Window->Handle && Window->Connection == Connection && Window->Mapped) {
            WAYLAND_PUSH(Cmd, Window->Id, WINDOW_ENTER, WIRE_UINT(Id));
            WaylandSubmit(Connection, Cmd);
        }
    }
}

static void
SendLogicalScreenState(connection* Connection, uint32_t ObjectId)
{
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, ObjectId, LOGICAL_SCREEN_LOGICAL_POSITION, WIRE_INT(0), WIRE_INT(0));
    WAYLAND_PUSH(Cmd, ObjectId, LOGICAL_SCREEN_LOGICAL_SIZE, WIRE_INT((int32_t)Wm->LogicalWidth),
                 WIRE_INT((int32_t)Wm->LogicalHeight));

    if (WaylandVersion(Connection, ObjectId) < 3)
        WAYLAND_PUSH(Cmd, ObjectId, LOGICAL_SCREEN_DONE);

    WaylandSubmit(Connection, Cmd);
}

static void
LogicalScreenManagerGetLogicalScreen(connection* Connection, uint32_t ObjectId, uint32_t Id, uint32_t Screen)
{
    uint32_t Version = WaylandVersion(Connection, ObjectId);
    if (!WaylandCreate(Connection, Id, Object_LogicalScreen, Version, nullptr))
        return;

    wayland_buffer* Cmd = &Wm->WaylandCmd;
    if (Version >= LOGICAL_SCREEN_NAME_SINCE) {
        WAYLAND_PUSH(Cmd, Id, LOGICAL_SCREEN_NAME, WIRE_STRING("OUT-1"));
        WAYLAND_PUSH(Cmd, Id, LOGICAL_SCREEN_DESCRIPTION, WIRE_STRING("nyla-wm"));
    }

    WaylandSubmit(Connection, Cmd);
    SendLogicalScreenState(Connection, Id);

    if (Version >= LOGICAL_SCREEN_DONE_DEPRECATED_SINCE && WaylandVersion(Connection, Screen) >= SCREEN_DONE_SINCE) {
        WAYLAND_PUSH(Cmd, Screen, SCREEN_DONE);
        WaylandSubmit(Connection, Cmd);
    }
}

static void
SendScreen()
{
    for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
        surface_window* Window = &Wm->Windows[i];
        if (Window->Handle && Window->PanelId && Window->PanelCommitted)
            PanelConfigure(Window);
    }

    if (Wm->Lock.Window)
        LockConfigure(Wm->Lock.Window);

    if (!WaylandGlobalEnabled(Object_Screen)) {
        WaylandEnableGlobal(Object_Screen);
        return;
    }

    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        connection* Connection = &Wm->Connections[i];
        if (!Connection->Used || Connection->Failed)
            continue;

        for (uint32_t Id = 0; (Id = WaylandNextOf(Connection, Object_LogicalScreen, Id));)
            SendLogicalScreenState(Connection, Id);

        for (uint32_t Id = 0; (Id = WaylandNextOf(Connection, Object_Screen, Id));)
            SendScreenState(Connection, Id);
    }
}

static void
WindowRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case WINDOW_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyWindow(Connection, M->Object);
    } break;

    case WINDOW_ATTACH: {
        uint32_t BackbufferId = WaylandObjectOrNull(Connection, M, Object_Backbuffer);
        int32_t X = WaylandInt(Connection, M);
        int32_t Y = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            WindowAttach(Connection, M->Object, BackbufferId, X, Y);
    } break;

    case WINDOW_DAMAGE: {
        int32_t X = WaylandInt(Connection, M);
        int32_t Y = WaylandInt(Connection, M);
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            WindowDamage(Connection, M->Object, X, Y, Width, Height);
    } break;

    case WINDOW_FRAME: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            WindowFrame(Connection, M->Object, Id);
    } break;

    case WINDOW_SET_OPAQUE_REGION: {
        uint32_t Region = WaylandObjectOrNull(Connection, M, Object_Region);
        if (WaylandEndRequest(Connection, M))
            WindowSetOpaqueRegion(Connection, M->Object, Region);
    } break;

    case WINDOW_SET_INPUT_REGION: {
        uint32_t Region = WaylandObjectOrNull(Connection, M, Object_Region);
        if (WaylandEndRequest(Connection, M))
            WindowSetInputRegion(Connection, M->Object, Region);
    } break;

    case WINDOW_COMMIT: {
        if (WaylandEndRequest(Connection, M) && SyncCommitReady(Connection, M->Object))
            WindowCommitImported(Connection, M->Object);
    } break;

    case WINDOW_SET_BUFFER_TRANSFORM: {
        if (!WaylandRequireVersion(Connection, M, 2))
            return;

        int32_t Transform = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            (void)Transform;
    } break;

    case WINDOW_SET_BUFFER_SCALE: {
        if (!WaylandRequireVersion(Connection, M, 3))
            return;

        int32_t Scale = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            WindowSetBackbufferScale(Connection, M->Object, Scale);
    } break;

    case WINDOW_DAMAGE_BUFFER: {
        if (!WaylandRequireVersion(Connection, M, 4))
            return;

        int32_t X = WaylandInt(Connection, M);
        int32_t Y = WaylandInt(Connection, M);
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            WindowDamageBackbuffer(Connection, M->Object, X, Y, Width, Height);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
RegionRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case REGION_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyRegion(Connection, M->Object);
    } break;

    case REGION_ADD: {
        int32_t X = WaylandInt(Connection, M);
        int32_t Y = WaylandInt(Connection, M);
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            RegionAppend(Connection, M->Object, X, Y, Width, Height, false);
    } break;

    case REGION_SUBTRACT: {
        int32_t X = WaylandInt(Connection, M);
        int32_t Y = WaylandInt(Connection, M);
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            RegionAppend(Connection, M->Object, X, Y, Width, Height, true);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
CompositorRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case COMPOSITOR_CREATE_SURFACE: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            CompositorCreateWindow(Connection, M->Object, Id);
    } break;

    case COMPOSITOR_CREATE_REGION: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            CompositorCreateRegion(Connection, M->Object, Id);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ChildRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CHILD_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyChild(Connection, M->Object);
    } break;

    case CHILD_SET_POSITION: {
        int32_t X = WaylandInt(Connection, M);
        int32_t Y = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            ChildSetPosition(Connection, M->Object, X, Y);
    } break;

    case CHILD_PLACE_ABOVE: {
        uint32_t Sibling = WaylandObject(Connection, M, Object_Window);
        if (WaylandEndRequest(Connection, M))
            ChildPlace(Connection, M->Object, Sibling, true);
    } break;

    case CHILD_PLACE_BELOW: {
        uint32_t Sibling = WaylandObject(Connection, M, Object_Window);
        if (WaylandEndRequest(Connection, M))
            ChildPlace(Connection, M->Object, Sibling, false);
    } break;

    case CHILD_SET_SYNC: {
    } break;

    case CHILD_SET_DESYNC: {
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ChildManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CHILD_MANAGER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case CHILD_MANAGER_GET_SUBSURFACE: {
        uint32_t Id = WaylandUint(Connection, M);
        uint32_t WindowId = WaylandObject(Connection, M, Object_Window);
        uint32_t ParentId = WaylandObject(Connection, M, Object_Window);
        if (WaylandEndRequest(Connection, M))
            ChildManagerGetChild(Connection, M->Object, Id, WindowId, ParentId);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ViewportRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case VIEWPORT_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyViewport(Connection, M->Object);
    } break;

    case VIEWPORT_SET_SOURCE: {
        double X = WaylandFixed(Connection, M);
        double Y = WaylandFixed(Connection, M);
        double Width = WaylandFixed(Connection, M);
        double Height = WaylandFixed(Connection, M);
        if (WaylandEndRequest(Connection, M))
            ViewportSetSource(Connection, M->Object, X, Y, Width, Height);
    } break;

    case VIEWPORT_SET_DESTINATION: {
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            ViewportSetDestination(Connection, M->Object, Width, Height);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ViewporterRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case VIEWPORTER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case VIEWPORTER_GET_VIEWPORT: {
        uint32_t Id = WaylandUint(Connection, M);
        uint32_t WindowId = WaylandObject(Connection, M, Object_Window);
        if (WaylandEndRequest(Connection, M))
            ViewporterGetViewport(Connection, M->Object, Id, WindowId);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
PresentationRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case PRESENTATION_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case PRESENTATION_FEEDBACK: {
        uint32_t WindowId = WaylandObject(Connection, M, Object_Window);
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PresentationFeedback(Connection, M->Object, WindowId, Id);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ClientRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CLIENT_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyClient(Connection, M->Object);
    } break;

    case CLIENT_SET_PARENT: {
        uint32_t ParentId = WaylandObjectOrNull(Connection, M, Object_Client);
        if (WaylandEndRequest(Connection, M))
            ClientSetParent(Connection, M->Object, ParentId);
    } break;

    case CLIENT_SET_TITLE: {
        char* Title = WaylandString(Connection, M);
        if (WaylandEndRequest(Connection, M))
            ClientSetTitle(Connection, M->Object, Title);
    } break;

    case CLIENT_SET_APP_ID: {
        char* AppId = WaylandString(Connection, M);
        if (WaylandEndRequest(Connection, M))
            ClientSetAppId(Connection, M->Object, AppId);
    } break;

    case CLIENT_SHOW_WINDOW_MENU: {
        WaylandObject(Connection, M, Object_Input);
        uint32_t Serial = WaylandUint(Connection, M);
        int32_t X = WaylandInt(Connection, M);
        int32_t Y = WaylandInt(Connection, M);
        (void)Serial;
        (void)X;
        (void)Y;
    } break;

    case CLIENT_MOVE: {
        WaylandObject(Connection, M, Object_Input);
        uint32_t Serial = WaylandUint(Connection, M);
        (void)Serial;
    } break;

    case CLIENT_RESIZE: {
        WaylandObject(Connection, M, Object_Input);
        uint32_t Serial = WaylandUint(Connection, M);
        uint32_t Edges = WaylandUint(Connection, M);
        (void)Serial;
        (void)Edges;
    } break;

    case CLIENT_SET_MAX_SIZE: {
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            ClientSetMaxSize(Connection, M->Object, Width, Height);
    } break;

    case CLIENT_SET_MIN_SIZE: {
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            ClientSetMinSize(Connection, M->Object, Width, Height);
    } break;

    case CLIENT_SET_MAXIMIZED: {
        if (WaylandEndRequest(Connection, M))
            ClientRequestState(Connection, M->Object);
    } break;

    case CLIENT_UNSET_MAXIMIZED: {
        if (WaylandEndRequest(Connection, M))
            ClientRequestState(Connection, M->Object);
    } break;

    case CLIENT_SET_FULLSCREEN: {
        WaylandObjectOrNull(Connection, M, Object_Screen);
        if (WaylandEndRequest(Connection, M))
            ClientSetFullscreenState(Connection, M->Object, true);
    } break;

    case CLIENT_UNSET_FULLSCREEN: {
        if (WaylandEndRequest(Connection, M))
            ClientSetFullscreenState(Connection, M->Object, false);
    } break;

    case CLIENT_SET_MINIMIZED: {
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
PopupRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case POPUP_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyPopup(Connection, M->Object);
    } break;

    case POPUP_GRAB: {
        uint32_t InputId = WaylandObject(Connection, M, Object_Input);
        uint32_t Serial = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PopupGrab(Connection, M->Object, InputId, Serial);
    } break;

    case POPUP_REPOSITION: {
        if (!WaylandRequireVersion(Connection, M, 3))
            return;

        uint32_t PopupPlacementId = WaylandObject(Connection, M, Object_PopupPlacement);
        uint32_t Token = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PopupReposition(Connection, M->Object, PopupPlacementId, Token);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ShellRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case SHELL_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyShell(Connection, M->Object);
    } break;

    case SHELL_GET_TOPLEVEL: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            ShellGetClient(Connection, M->Object, Id);
    } break;

    case SHELL_GET_POPUP: {
        uint32_t Id = WaylandUint(Connection, M);
        uint32_t ParentId = WaylandObjectOrNull(Connection, M, Object_Shell);
        uint32_t PopupPlacementId = WaylandObject(Connection, M, Object_PopupPlacement);
        if (WaylandEndRequest(Connection, M))
            ShellGetPopup(Connection, M->Object, Id, ParentId, PopupPlacementId);
    } break;

    case SHELL_SET_WINDOW_GEOMETRY: {
        int32_t X = WaylandInt(Connection, M);
        int32_t Y = WaylandInt(Connection, M);
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            ShellSetWindowGeometry(Connection, M->Object, X, Y, Width, Height);
    } break;

    case SHELL_ACK_CONFIGURE: {
        uint32_t Serial = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            ShellAckConfigure(Connection, M->Object, Serial);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
PopupPlacementRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case POPUP_PLACEMENT_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyPopupPlacement(Connection, M->Object);
    } break;

    case POPUP_PLACEMENT_SET_SIZE: {
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PopupPlacementSetSize(Connection, M->Object, Width, Height);
    } break;

    case POPUP_PLACEMENT_SET_ANCHOR_RECT: {
        int32_t X = WaylandInt(Connection, M);
        int32_t Y = WaylandInt(Connection, M);
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PopupPlacementSetAnchorRect(Connection, M->Object, X, Y, Width, Height);
    } break;

    case POPUP_PLACEMENT_SET_ANCHOR: {
        uint32_t Anchor = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PopupPlacementSetAnchor(Connection, M->Object, Anchor);
    } break;

    case POPUP_PLACEMENT_SET_GRAVITY: {
        uint32_t Gravity = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PopupPlacementSetGravity(Connection, M->Object, Gravity);
    } break;

    case POPUP_PLACEMENT_SET_CONSTRAINT_ADJUSTMENT: {
        uint32_t Adjustment = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            (void)Adjustment;
    } break;

    case POPUP_PLACEMENT_SET_OFFSET: {
        int32_t X = WaylandInt(Connection, M);
        int32_t Y = WaylandInt(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PopupPlacementSetOffset(Connection, M->Object, X, Y);
    } break;

    case POPUP_PLACEMENT_SET_REACTIVE: {
        if (!WaylandRequireVersion(Connection, M, 3))
            return;

    } break;

    case POPUP_PLACEMENT_SET_PARENT_SIZE: {
        if (!WaylandRequireVersion(Connection, M, 3))
            return;

        WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        (void)Height;
    } break;

    case POPUP_PLACEMENT_SET_PARENT_CONFIGURE: {
        if (!WaylandRequireVersion(Connection, M, 3))
            return;

        uint32_t Serial = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            (void)Serial;
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
WmBaseRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case WM_BASE_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case WM_BASE_CREATE_POSITIONER: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            WmBaseCreatePopupPlacement(Connection, M->Object, Id);
    } break;

    case WM_BASE_GET_XDG_SURFACE: {
        uint32_t Id = WaylandUint(Connection, M);
        uint32_t WindowId = WaylandObject(Connection, M, Object_Window);
        if (WaylandEndRequest(Connection, M))
            WmBaseGetShell(Connection, M->Object, Id, WindowId);
    } break;

    case WM_BASE_PONG: {
        uint32_t Serial = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            (void)Serial;
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
DecorationRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case DECORATION_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyDecoration(Connection, M->Object);
    } break;

    case DECORATION_SET_MODE: {
        uint32_t Mode = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            DecorationSetMode(Connection, M->Object, Mode);
    } break;

    case DECORATION_UNSET_MODE: {
        if (WaylandEndRequest(Connection, M))
            DecorationUnsetMode(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
DecorationManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case DECORATION_MANAGER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case DECORATION_MANAGER_GET_TOPLEVEL_DECORATION: {
        uint32_t Id = WaylandUint(Connection, M);
        uint32_t ClientId = WaylandObject(Connection, M, Object_Client);
        if (WaylandEndRequest(Connection, M))
            DecorationManagerGetClientDecoration(Connection, M->Object, Id, ClientId);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
KdeDecorationRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case KDE_DECORATION_RELEASE: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case KDE_DECORATION_REQUEST_MODE: {
        uint32_t Mode = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            (void)Mode;
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
KdeDecorationManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case KDE_DECORATION_MANAGER_CREATE: {
        uint32_t Id = WaylandUint(Connection, M);
        uint32_t Window = WaylandObject(Connection, M, Object_Window);
        if (WaylandEndRequest(Connection, M))
            ServerDecorationManagerCreate(Connection, M->Object, Id, Window);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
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

static void
LockWindowRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case LOCK_WINDOW_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyLockWindow(Connection, M->Object);
    } break;

    case LOCK_WINDOW_ACK_CONFIGURE: {
        uint32_t Serial = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            LockWindowAckConfigure(Connection, M->Object, Serial);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
LockRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case LOCK_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            LockRequestDestroy(Connection, M->Object);
    } break;

    case LOCK_GET_LOCK_SURFACE: {
        uint32_t Id = WaylandUint(Connection, M);
        uint32_t WindowId = WaylandObject(Connection, M, Object_Window);
        uint32_t Screen = WaylandObject(Connection, M, Object_Screen);
        if (WaylandEndRequest(Connection, M))
            LockGetWindow(Connection, M->Object, Id, WindowId, Screen);
    } break;

    case LOCK_UNLOCK_AND_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            LockUnlockAndDestroy(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
LockManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case LOCK_MANAGER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case LOCK_MANAGER_LOCK: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            LockManagerLock(Connection, M->Object, Id);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ScreenRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case SCREEN_RELEASE: {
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
LogicalScreenRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case LOGICAL_SCREEN_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
LogicalScreenManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case LOGICAL_SCREEN_MANAGER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case LOGICAL_SCREEN_MANAGER_GET_XDG_OUTPUT: {
        uint32_t Id = WaylandUint(Connection, M);
        uint32_t Screen = WaylandObject(Connection, M, Object_Screen);
        if (WaylandEndRequest(Connection, M))
            LogicalScreenManagerGetLogicalScreen(Connection, M->Object, Id, Screen);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}
