static void
DisplayRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case DISPLAY_SYNC: {
        uint32_t Id = WaylandUint(Connection, M);
        if (!WaylandEndRequest(Connection, M) || !WaylandCreate(Connection, Id, Object_Callback, 1, nullptr))
            return;

        wayland_buffer* Cmd = &App->WaylandCmd;
        WAYLAND_PUSH(Cmd, Id, CALLBACK_DONE, WIRE_UINT(App->Serial));
        WaylandSubmit(Connection, Cmd);
        WaylandRemove(Connection, Id);
    } break;

    case DISPLAY_GET_REGISTRY: {
        uint32_t Id = WaylandUint(Connection, M);
        if (!WaylandEndRequest(Connection, M) || !WaylandCreate(Connection, Id, Object_Registry, 1, nullptr))
            return;

        wayland_buffer* Cmd = &App->WaylandCmd;
        for (uint32_t i = 0; i < COUNT(Globals); ++i) {
            if (App->GlobalsEnabled & (1u << i))
                WaylandPushGlobal(Cmd, Id, i);
        }

        WaylandSubmit(Connection, Cmd);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
RegistryRequest(connection* Connection, wayland_message* M)
{
    if (M->Opcode != REGISTRY_BIND) {
        WaylandBadMessage(Connection, M);
        return;
    }

    uint32_t Name = WaylandUint(Connection, M);
    char* Interface = WaylandString(Connection, M);
    uint32_t Version = WaylandUint(Connection, M);
    uint32_t Id = WaylandUint(Connection, M);
    if (!WaylandEndRequest(Connection, M))
        return;

    if (!Name || Name > COUNT(Globals) || !(App->GlobalsEnabled & (1u << (Name - 1)))) {
        WaylandError(Connection, M->Object, DISPLAY_ERROR_INVALID_OBJECT, "unknown global %u", Name);
        return;
    }

    global* Global = &Globals[Name - 1];
    if (strcmp(Interface, Global->Interface) || !Version || Version > Global->Version) {
        WaylandBadMessage(Connection, M);
        return;
    }

    if (!WaylandCreate(Connection, Id, Global->Kind, Version, nullptr))
        return;

    switch (Global->Kind) {
    case Object_Shm: {
        BindShm(Connection, Id);
    } break;

    case Object_Presentation: {
        BindPresentation(Connection, Id);
    } break;

    case Object_KdeDecorationManager: {
        BindServerDecorationManager(Connection, Id);
    } break;

    case Object_Input: {
        BindInput(Connection, Id);
    } break;

    case Object_Screen: {
        BindScreen(Connection, Id);
    } break;

    case Object_Dmabuf: {
        BindDmabuf(Connection, Id);
    } break;

    default: {
    } break;
    }
}

static void
WaylandDispatch(connection* Connection, wayland_message* M)
{
    switch (WaylandKind(Connection, M->Object)) {
    case Object_Display: {
        DisplayRequest(Connection, M);
    } break;

    case Object_Registry: {
        RegistryRequest(Connection, M);
    } break;

    case Object_Compositor: {
        CompositorRequest(Connection, M);
    } break;

    case Object_Window: {
        WindowRequest(Connection, M);
    } break;

    case Object_Region: {
        RegionRequest(Connection, M);
    } break;

    case Object_ChildManager: {
        ChildManagerRequest(Connection, M);
    } break;

    case Object_Child: {
        ChildRequest(Connection, M);
    } break;

    case Object_Shm: {
        ShmRequest(Connection, M);
    } break;

    case Object_ShmPool: {
        ShmPoolRequest(Connection, M);
    } break;

    case Object_Backbuffer: {
        BackbufferRequest(Connection, M);
    } break;

    case Object_WmBase: {
        WmBaseRequest(Connection, M);
    } break;

    case Object_PopupPlacement: {
        PopupPlacementRequest(Connection, M);
    } break;

    case Object_Shell: {
        ShellRequest(Connection, M);
    } break;

    case Object_Client: {
        ClientRequest(Connection, M);
    } break;

    case Object_Popup: {
        PopupRequest(Connection, M);
    } break;

    case Object_DecorationManager: {
        DecorationManagerRequest(Connection, M);
    } break;

    case Object_Decoration: {
        DecorationRequest(Connection, M);
    } break;

    case Object_KdeDecorationManager: {
        KdeDecorationManagerRequest(Connection, M);
    } break;

    case Object_KdeDecoration: {
        KdeDecorationRequest(Connection, M);
    } break;

    case Object_Viewporter: {
        ViewporterRequest(Connection, M);
    } break;

    case Object_ActivationManager: {
        ActivationManagerRequest(Connection, M);
    } break;

    case Object_ActivationToken: {
        ActivationTokenRequest(Connection, M);
    } break;

    case Object_Viewport: {
        ViewportRequest(Connection, M);
    } break;

    case Object_SyncManager: {
        SyncManagerRequest(Connection, M);
    } break;

    case Object_SyncTimeline: {
        SyncTimelineRequest(Connection, M);
    } break;

    case Object_SyncSurface: {
        SyncSurfaceRequest(Connection, M);
    } break;

    case Object_Presentation: {
        PresentationRequest(Connection, M);
    } break;

    case Object_LogicalScreenManager: {
        LogicalScreenManagerRequest(Connection, M);
    } break;

    case Object_LogicalScreen: {
        LogicalScreenRequest(Connection, M);
    } break;

    case Object_Screen: {
        ScreenRequest(Connection, M);
    } break;

    case Object_PanelManager: {
        PanelManagerRequest(Connection, M);
    } break;

    case Object_Panel: {
        PanelRequest(Connection, M);
    } break;

    case Object_LockManager: {
        LockManagerRequest(Connection, M);
    } break;

    case Object_Lock: {
        LockRequest(Connection, M);
    } break;

    case Object_LockWindow: {
        LockWindowRequest(Connection, M);
    } break;

    case Object_Input: {
        InputRequest(Connection, M);
    } break;

    case Object_Pointer: {
        PointerRequest(Connection, M);
    } break;

    case Object_Keyboard: {
        KeyboardRequest(Connection, M);
    } break;

    case Object_DataManager: {
        DataManagerRequest(Connection, M);
    } break;

    case Object_DataSource: {
        DataSourceRequest(Connection, M);
    } break;

    case Object_DataDevice: {
        DataDeviceRequest(Connection, M);
    } break;

    case Object_DataOffer: {
        DataOfferRequest(Connection, M);
    } break;

    case Object_PrimaryManager: {
        PrimaryManagerRequest(Connection, M);
    } break;

    case Object_PrimarySource: {
        PrimarySourceRequest(Connection, M);
    } break;

    case Object_PrimaryDevice: {
        PrimaryDeviceRequest(Connection, M);
    } break;

    case Object_PrimaryOffer: {
        PrimaryOfferRequest(Connection, M);
    } break;

    case Object_ControlManager: {
        ControlManagerRequest(Connection, M);
    } break;

    case Object_ControlSource: {
        ControlSourceRequest(Connection, M);
    } break;

    case Object_ControlDevice: {
        ControlDeviceRequest(Connection, M);
    } break;

    case Object_ControlOffer: {
        ControlOfferRequest(Connection, M);
    } break;

    case Object_Dmabuf: {
        DmabufRequest(Connection, M);
    } break;

    case Object_DmabufParams: {
        DmabufParamsRequest(Connection, M);
    } break;

    case Object_DmabufFeedback: {
        DmabufFeedbackRequest(Connection, M);
    } break;

    case Object_CaptureManager: {
        CaptureManagerRequest(Connection, M);
    } break;

    case Object_CaptureSession: {
        CaptureSessionRequest(Connection, M);
    } break;

    case Object_CaptureFrame: {
        CaptureFrameRequest(Connection, M);
    } break;

    case Object_CursorSession: {
        CursorSessionRequest(Connection, M);
    } break;

    case Object_ScreenSourceManager: {
        ScreenSourceManagerRequest(Connection, M);
    } break;

    case Object_CursorShapeManager: {
        CursorShapeManagerRequest(Connection, M);
    } break;

    case Object_CursorShapeDevice: {
        CursorShapeDeviceRequest(Connection, M);
    } break;

    case Object_CaptureSource: {
        if (M->Opcode != CAPTURE_SOURCE_DESTROY)
            WaylandBadMessage(Connection, M);
        else if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case Object_None: {
        WaylandError(Connection, 1, DISPLAY_ERROR_INVALID_OBJECT, "unknown object %u", M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }

    WaylandEndRequest(Connection, M);
}

static void
WaylandDestroyObject(connection* Connection, uint32_t Id)
{
    switch (WaylandKind(Connection, Id)) {
    case Object_Window: {
        DestroyWindow(Connection, Id);
    } break;

    case Object_Region: {
        DestroyRegion(Connection, Id);
    } break;

    case Object_Child: {
        DestroyChild(Connection, Id);
    } break;

    case Object_ShmPool: {
        DestroyBackbufferPool(Connection, Id);
    } break;

    case Object_Backbuffer: {
        DestroyBackbuffer(Connection, Id);
    } break;

    case Object_PopupPlacement: {
        DestroyPopupPlacement(Connection, Id);
    } break;

    case Object_Shell: {
        DestroyShell(Connection, Id);
    } break;

    case Object_Client: {
        DestroyClient(Connection, Id);
    } break;

    case Object_Popup: {
        DestroyPopup(Connection, Id);
    } break;

    case Object_Decoration: {
        DestroyDecoration(Connection, Id);
    } break;

    case Object_Viewport: {
        DestroyViewport(Connection, Id);
    } break;

    case Object_SyncTimeline: {
        DestroySyncTimeline(Connection, Id);
    } break;

    case Object_SyncSurface: {
        DestroySyncSurface(Connection, Id);
    } break;

    case Object_Panel: {
        DestroyPanel(Connection, Id);
    } break;

    case Object_Lock: {
        DestroyLock(Connection, Id);
    } break;

    case Object_LockWindow: {
        DestroyLockWindow(Connection, Id);
    } break;

    case Object_DataSource: {
        DestroySource(Connection, Id);
    } break;

    case Object_PrimarySource: {
        DestroySource(Connection, Id);
    } break;

    case Object_ControlSource: {
        DestroySource(Connection, Id);
    } break;

    case Object_DmabufParams: {
        DestroyDmabufParams(Connection, Id);
    } break;

    case Object_CaptureSession: {
        DestroyCaptureSession(Connection, Id);
    } break;

    case Object_CaptureFrame: {
        DestroyCaptureFrame(Connection, Id);
    } break;

    default: {
        WaylandRemove(Connection, Id);
    } break;
    }
}

static bool
WaylandStalled(connection* Connection)
{
    return Connection->SyncWaitWindow || Connection->ImportWindow;
}

static void
WaylandDropConnection(connection* Connection)
{
    uint32_t Index = (uint32_t)(Connection - App->Connections);
    WaylandFlushNow(Connection);

    if (Connection->Receive == IoUringRequest_Pending)
        IoUringCancel(IoUringEvent_Receive, Index);

    if (Connection->Send == IoUringRequest_Pending)
        IoUringCancel(IoUringEvent_Send, Index);

    if (Connection->SyncWait == IoUringRequest_Pending)
        IoUringCancel(IoUringEvent_SyncWait, Index);

    if (Connection->Hangup == IoUringRequest_Pending)
        IoUringCancel(IoUringEvent_Hangup, Index);

    IoUringClose(Connection->Fd);
    Connection->Fd = -1;
    WaylandCloseOutFds(Connection, Connection->OutFdCount);

    for (uint32_t i = 0; i < Connection->InFdCount; ++i)
        IoUringClose(Connection->InFds[i]);

    if (Connection->SyncWaitWindow)
        IoUringClose(Connection->SyncWaitFd);

    Connection->SyncWaitWindow = 0;
    Connection->ImportWindow = 0;
    Connection->InFdCount = 0;
    Connection->OutSize = 0;

    if (App->Keyboard.LeftConnection == Connection) {
        App->Keyboard.LeftConnection = nullptr;
        App->Keyboard.LeftSerial = 0;
    }

    for (uint32_t Id = 1; Id < Connection->Top; ++Id) {
        if (WaylandKind(Connection, Id))
            WaylandDestroyObject(Connection, Id);
    }

    for (uint32_t i = 0; i < Connection->ServerTop; ++i) {
        uint32_t Id = SERVER_ID + i;
        if (WaylandKind(Connection, Id))
            WaylandDestroyObject(Connection, Id);
    }

    Connection->Used = false;
}

static bool
WaylandSlotFree(connection* Connection)
{
    return !Connection->Used && !Connection->Receive && !Connection->Send && !Connection->SyncWait && !Connection->Hangup;
}

static void
WaylandAccept(int Fd)
{
    if (Fd < 0)
        return;

    connection* Connection = nullptr;
    for (uint32_t i = 0; i < MAX_CONNECTIONS && !Connection; ++i) {
        if (WaylandSlotFree(&App->Connections[i]))
            Connection = &App->Connections[i];
    }

    ucred Cred{};
    socklen_t CredSize = sizeof(Cred);
    if (!Connection || getsockopt(Fd, SOL_SOCKET, SO_PEERCRED, &Cred, &CredSize) < 0) {
        IoUringClose(Fd);
        return;
    }

    *Connection = connection{};
    Connection->Used = true;
    Connection->Fd = Fd;
    Connection->Pid = Cred.pid;
    WaylandCreate(Connection, 1, Object_Display, 1, nullptr);
}

static void
WaylandProcess(connection* Connection)
{
    wayland_message Message{};
    while (!WaylandStalled(Connection) && WaylandNext(Connection, &Message))
        WaylandDispatch(Connection, &Message);
}

static void
WaylandArm(connection* Connection)
{
    uint32_t Index = (uint32_t)(Connection - App->Connections);
    if (!WaylandStalled(Connection)) {
        if (!Connection->Receive)
            WaylandReceive(Connection);

        return;
    }

    if (!Connection->Hangup) {
        Connection->Hangup = IoUringRequest_Pending;
        IoUringPoll(IoUringEvent_Hangup, Index, 0, Connection->Fd, 0);
    }

    if (Connection->SyncWaitWindow && !Connection->SyncWait) {
        Connection->SyncWait = IoUringRequest_Pending;
        IoUringPoll(IoUringEvent_SyncWait, Index, 0, Connection->SyncWaitFd, POLLIN);
    }
}

static void
WaylandComplete(connection* Connection)
{
    if (!Connection->Used) {
        if (Connection->Receive == IoUringRequest_Done)
            WaylandFinishReceive(Connection);

        if (Connection->Send == IoUringRequest_Done)
            Connection->Send = IoUringRequest_None;

        if (Connection->SyncWait == IoUringRequest_Done)
            Connection->SyncWait = IoUringRequest_None;

        if (Connection->Hangup == IoUringRequest_Done)
            Connection->Hangup = IoUringRequest_None;

        return;
    }

    if (Connection->Hangup == IoUringRequest_Done) {
        Connection->Hangup = IoUringRequest_None;
        Connection->Failed = Connection->Failed || WaylandStalled(Connection);
    }

    if (Connection->SyncWait == IoUringRequest_Done && !Connection->Failed) {
        uint32_t WindowId = Connection->SyncWaitWindow;
        IoUringClose(Connection->SyncWaitFd);
        Connection->SyncWait = IoUringRequest_None;
        Connection->SyncWaitWindow = 0;
        WindowCommitImported(Connection, WindowId);
        WaylandProcess(Connection);
    }

    if (Connection->Receive == IoUringRequest_Done) {
        WaylandFinishReceive(Connection);
        WaylandProcess(Connection);
    }

    if (Connection->Failed)
        WaylandDropConnection(Connection);
}

static void
WaylandImport(connection* Connection)
{
    uint32_t WindowId = Connection->ImportWindow;
    Connection->ImportWindow = 0;
    ImportBackbufferPool(WindowFromObject(Connection, WindowId)->PendingBackbuffer->Pool);
    WindowCommit(Connection, WindowId);
    WaylandProcess(Connection);
}

static bool
WaylandListen(const char* Path)
{
    sockaddr_un Address{};
    Address.sun_family = AF_UNIX;
    size_t Length = strlen(Path);
    if (Path[0] != '/' || Length >= sizeof(Address.sun_path) || App->ListenFd >= 0)
        return false;

    memcpy(Address.sun_path, Path, Length + 1);
    char LockPath[sizeof(Address.sun_path) + sizeof(".lock")];
    snprintf(LockPath, sizeof(LockPath), "%s.lock", Path);

    int LockFd = open(LockPath, O_CREAT | O_RDONLY | O_CLOEXEC | O_NOFOLLOW, 0660);
    if (LockFd < 0)
        return false;

    if (flock(LockFd, LOCK_EX | LOCK_NB) < 0) {
        close(LockFd);
        return false;
    }

    int Fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (Fd < 0) {
        close(LockFd);
        return false;
    }

    struct stat Info{};
    int Result = lstat(Path, &Info);
    bool Available = Result < 0 ? errno == ENOENT
                               : S_ISSOCK(Info.st_mode) && Info.st_uid == getuid() && unlink(Path) == 0;
    if (!Available || bind(Fd, (sockaddr*)&Address, sizeof(Address)) < 0) {
        close(Fd);
        close(LockFd);
        return false;
    }

    if (listen(Fd, SOMAXCONN) < 0) {
        unlink(Path);
        close(Fd);
        close(LockFd);
        return false;
    }

    App->ListenFd = Fd;
    App->ListenLockFd = LockFd;
    return true;
}
