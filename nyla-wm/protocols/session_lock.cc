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

static void
LockConfigure(surface_window* Window)
{
    if (Window->LockSerial && Window->LockWidth == App->LogicalWidth &&
        Window->LockHeight == App->LogicalHeight)
        return;

    Window->LockWidth = App->LogicalWidth;
    Window->LockHeight = App->LogicalHeight;
    Window->LockSerial = NextSerial();
    wayland_buffer* Cmd = &App->WaylandCmd;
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

    if (App->Lock.Window == Window)
        App->Lock.Window = nullptr;

    Window->LockId = 0;
    Window->Mapped = false;
    App->RenderDirty = true;
    App->Pointer.Dirty = true;
}

static bool
IsCurrentLock(connection* Connection, uint32_t Id)
{
    return App->Lock.Connection == Connection && App->Lock.Id == Id;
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

    if (Current && App->Lock.Window) {
        WaylandError(Connection, ObjectId, LOCK_ERROR_DUPLICATE_OUTPUT, "output already has a lock surface");
        return;
    }

    if (!WaylandCreate(Connection, Id, Object_LockWindow, 1, Window))
        return;

    if (!Current)
        return;

    Window->LockId = (uint16_t)Id;
    Window->Kind = WindowKind_Lock;
    App->Lock.Window = Window;
    LockConfigure(Window);
}

static void
LockEnd()
{
    App->Lock.Active = false;
    App->Lock.Sent = false;
    App->Lock.Serial = 0;
    App->LayoutDirty = true;
    App->RenderDirty = true;
    App->Pointer.Dirty = true;
    LOG("nyla-wm: session unlocked");
}

static void
DestroyLock(connection* Connection, uint32_t ObjectId)
{
    WaylandRemove(Connection, ObjectId);
    if (!IsCurrentLock(Connection, ObjectId))
        return;

    App->Lock.Id = 0;
    App->Lock.Connection = nullptr;
    App->Lock.Sent = false;
    if (App->Lock.Window) {
        WaylandSetData(Connection, App->Lock.Window->LockId, nullptr);
        App->Lock.Window->LockId = 0;
        App->Lock.Window->Mapped = false;
        App->RenderDirty = true;
        App->Lock.Window = nullptr;
    }

    if (App->Lock.Cancelled && !App->Lock.Replacement) {
        LockEnd();
        return;
    }

    LOG("nyla-wm: lock client is gone; the session stays locked, press a key to start nyla-lock again");
}

static void
LockRequestDestroy(connection* Connection, uint32_t ObjectId)
{
    if (IsCurrentLock(Connection, ObjectId) && App->Lock.Sent) {
        WaylandError(Connection, ObjectId, LOCK_ERROR_INVALID_DESTROY, "destroy after locked; unlock instead");
        return;
    }

    if (IsCurrentLock(Connection, ObjectId))
        App->Lock.Cancelled = true;

    DestroyLock(Connection, ObjectId);
}

static void
LockUnlockAndDestroy(connection* Connection, uint32_t ObjectId)
{
    if (IsCurrentLock(Connection, ObjectId) && !App->Lock.Sent) {
        WaylandError(Connection, ObjectId, LOCK_ERROR_INVALID_UNLOCK, "unlock before locked");
        return;
    }

    if (IsCurrentLock(Connection, ObjectId)) {
        App->Lock.Id = 0;
        App->Lock.Connection = nullptr;
        LockEnd();
    }

    WaylandRemove(Connection, ObjectId);
}

static void
LockManagerLock(connection* Connection, uint32_t ObjectId, uint32_t Id)
{
    if (!WaylandCreate(Connection, Id, Object_Lock, 1, nullptr))
        return;

    if (App->Lock.Id) {
        wayland_buffer* Cmd = &App->WaylandCmd;
        WAYLAND_PUSH(Cmd, Id, LOCK_FINISHED);
        WaylandSubmit(Connection, Cmd);
        return;
    }

    App->Lock.Id = (uint16_t)Id;
    App->Lock.Connection = Connection;
    App->Lock.Sent = false;
    App->Lock.Cancelled = false;
    App->Lock.Replacement = App->Lock.Active;

    if (App->Lock.Active)
        return;

    App->Lock.Active = true;
    App->Lock.Serial = ++App->Lock.Count;
    App->LayoutDirty = true;
    App->RenderDirty = true;
    App->Pointer.Dirty = true;
    LOG("nyla-wm: session locked");
}

static void
LockSendLocked()
{
    session_lock* Lock = &App->Lock;
    if (!Lock->Id || Lock->Sent || !Lock->Serial || Lock->Shown != Lock->Serial)
        return;

    Lock->Sent = true;
    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, Lock->Id, LOCK_LOCKED);
    WaylandSubmit(Lock->Connection, Cmd);
}

static bool
WindowInLock(surface_window* Window)
{
    for (uint32_t i = 0; Window && i < MAX_WINDOWS; ++i) {
        if (Window->Kind == WindowKind_Lock)
            return Window->LockId && Window == App->Lock.Window;

        Window = Window->Parent;
    }

    return false;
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
