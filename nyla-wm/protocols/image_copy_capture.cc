static void
CaptureRelease(capture_session* Session)
{
    if (!Session->Pool)
        return;

    UnrefBackbufferPool(Session->Pool);
    Session->Pool = nullptr;
    Session->BackbufferDamageCount = 0;
    Session->Pending = false;
}

static void
CaptureFail(capture_session* Session, uint32_t Reason)
{
    CaptureRelease(Session);
    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, Session->FrameId, CAPTURE_FRAME_FAILED, WIRE_UINT(Reason));
    WaylandSubmit(Session->Connection, Cmd);
}

static void
CaptureSendConstraints(capture_session* Session)
{
    Session->Width = App->Screen.Width;
    Session->Height = App->Screen.Height;
    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, Session->Id, CAPTURE_SESSION_BUFFER_SIZE, WIRE_UINT(Session->Width),
                 WIRE_UINT(Session->Height));
    WAYLAND_PUSH(Cmd, Session->Id, CAPTURE_SESSION_SHM_FORMAT, WIRE_UINT(SHM_FORMAT_XRGB8888));
    WAYLAND_PUSH(Cmd, Session->Id, CAPTURE_SESSION_DONE);
    WaylandSubmit(Session->Connection, Cmd);
}

static void
UpdateScreenShareConstraints()
{
    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        capture_session* Session = &App->CaptureSessions[i];
        bool Matches = Session->Width == App->Screen.Width && Session->Height == App->Screen.Height;
        if (!Session->Connection || Matches)
            continue;

        if (Session->Pool)
            CaptureFail(Session, CAPTURE_FAILURE_BUFFER_CONSTRAINTS);

        if (Session->Id)
            CaptureSendConstraints(Session);
    }
}

static void
CaptureFinish(capture_session* Session, uint64_t Ns)
{
    if (Session->Status != CaptureStatus_Ready) {
        CaptureFail(Session, Session->Status == CaptureStatus_Constraints ? CAPTURE_FAILURE_BUFFER_CONSTRAINTS : CAPTURE_FAILURE_UNKNOWN);
        return;
    }

    CaptureRelease(Session);
    uint32_t Frame = Session->FrameId;
    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, Frame, CAPTURE_FRAME_TRANSFORM, WIRE_UINT(SCREEN_TRANSFORM_NORMAL));

    for (uint32_t i = 0; i < Session->DamageCount; ++i) {
        rect Damage = Session->Damage[i];
        WAYLAND_PUSH(Cmd, Frame, CAPTURE_FRAME_DAMAGE, WIRE_INT(Damage.X), WIRE_INT(Damage.Y),
                     WIRE_INT(Damage.Width), WIRE_INT(Damage.Height));
    }

    uint64_t Seconds = Ns / 1000000000ull;
    WAYLAND_PUSH(Cmd, Frame, CAPTURE_FRAME_PRESENTATION_TIME, WIRE_UINT((uint32_t)(Seconds >> 32)),
                 WIRE_UINT((uint32_t)Seconds), WIRE_UINT((uint32_t)(Ns % 1000000000ull)));
    WAYLAND_PUSH(Cmd, Frame, CAPTURE_FRAME_READY);
    WaylandSubmit(Session->Connection, Cmd);
    Session->DamageCount = 0;
}

static void
CaptureRetire(capture_session* Session)
{
    if (Session->Id || Session->FrameId)
        return;

    *Session = capture_session{};
}

static void
DestroyCaptureFrame(connection* Connection, uint32_t Id)
{
    capture_session* Session = (capture_session*)WaylandData(Connection, Id);
    if (Session) {
        if (Session->Pool)
            Session->Tracked = false;

        CaptureRelease(Session);
        Session->Backbuffer = nullptr;
        Session->FrameId = 0;
        Session->Captured = false;
        CaptureRetire(Session);
    }

    WaylandRemove(Connection, Id);
}

static void
CaptureFrameRequest(connection* Connection, wayland_message* M)
{
    capture_session* Session = (capture_session*)WaylandData(Connection, M->Object);

    switch (M->Opcode) {
    case CAPTURE_FRAME_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyCaptureFrame(Connection, M->Object);
    } break;

    case CAPTURE_FRAME_ATTACH_BUFFER: {
        backbuffer* Backbuffer = (backbuffer*)WaylandData(Connection, WaylandObject(Connection, M, Object_Backbuffer));
        if (!WaylandEndRequest(Connection, M) || !Backbuffer || !Session)
            break;

        if (Session->Captured) {
            WaylandError(Connection, M->Object, CAPTURE_FRAME_ERROR_ALREADY_CAPTURED, "already captured");
            break;
        }

        Session->Backbuffer = Backbuffer;
    } break;

    case CAPTURE_FRAME_DAMAGE_BUFFER: {
        int32_t X = WaylandInt(Connection, M);
        int32_t Y = WaylandInt(Connection, M);
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        if (!WaylandEndRequest(Connection, M))
            break;

        if (X < 0 || Y < 0 || Width <= 0 || Height <= 0) {
            WaylandError(Connection, M->Object, CAPTURE_FRAME_ERROR_INVALID_BUFFER_DAMAGE, "invalid buffer damage");
            break;
        }

        if (!Session)
            break;

        if (Session->Captured) {
            WaylandError(Connection, M->Object, CAPTURE_FRAME_ERROR_ALREADY_CAPTURED, "already captured");
            break;
        }

        rect Damage = RectClip(rect{X, Y, (uint32_t)Width, (uint32_t)Height}, Session->Width, Session->Height);
        RectListAdd(Session->BackbufferDamage, &Session->BackbufferDamageCount, CAPTURE_DAMAGE_RECTS, Damage);
    } break;

    case CAPTURE_FRAME_CAPTURE: {
        if (!WaylandEndRequest(Connection, M) || !Session)
            break;

        if (Session->Captured) {
            WaylandError(Connection, M->Object, CAPTURE_FRAME_ERROR_ALREADY_CAPTURED, "already captured");
            break;
        }

        if (!Session->Backbuffer) {
            WaylandError(Connection, M->Object, CAPTURE_FRAME_ERROR_NO_BUFFER, "no buffer attached");
            break;
        }

        Session->Captured = true;

        backbuffer* Backbuffer = Session->Backbuffer;
        backbuffer_pool* Pool = Backbuffer->Pool;
        bool Fits = Pool->Kind == BackbufferPoolKind_WaylandShm &&
                    Backbuffer->Format == SHM_FORMAT_XRGB8888 && Backbuffer->Width == Session->Width &&
                    Backbuffer->Height == Session->Height && Session->Width == App->Screen.Width &&
                    Session->Height == App->Screen.Height;
        if (!Fits) {
            CaptureFail(Session, CAPTURE_FAILURE_BUFFER_CONSTRAINTS);
            break;
        }

        ++Pool->Refs;
        Session->Pool = Pool;
        Session->Offset = Backbuffer->Offset;
        Session->Stride = Backbuffer->Stride;
        App->RenderDirty = true;
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
DestroyCaptureSession(connection* Connection, uint32_t Id)
{
    capture_session* Session = (capture_session*)WaylandData(Connection, Id);
    WaylandRemove(Connection, Id);
    if (!Session)
        return;

    Session->Id = 0;
    CaptureRetire(Session);
}

static void
CaptureSessionRequest(connection* Connection, wayland_message* M)
{
    capture_session* Session = (capture_session*)WaylandData(Connection, M->Object);

    switch (M->Opcode) {
    case CAPTURE_SESSION_CREATE_FRAME: {
        uint32_t Id = WaylandUint(Connection, M);
        if (!WaylandEndRequest(Connection, M))
            break;

        if (Session && Session->FrameId) {
            WaylandError(Connection, M->Object, CAPTURE_SESSION_ERROR_DUPLICATE_FRAME, "frame exists");
            break;
        }

        if (!WaylandCreate(Connection, Id, Object_CaptureFrame, WaylandVersion(Connection, M->Object), Session) ||
            !Session)
            break;

        Session->FrameId = (uint16_t)Id;
        Session->BackbufferDamageCount = 0;
    } break;

    case CAPTURE_SESSION_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyCaptureSession(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
CaptureCreateStopped(connection* Connection, uint32_t Version, uint32_t Id)
{
    if (!WaylandCreate(Connection, Id, Object_CaptureSession, Version, nullptr))
        return;

    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, Id, CAPTURE_SESSION_STOPPED);
    WaylandSubmit(Connection, Cmd);
}

static void
CaptureManagerRequest(connection* Connection, wayland_message* M)
{
    uint32_t Version = WaylandVersion(Connection, M->Object);

    switch (M->Opcode) {
    case CAPTURE_MANAGER_CREATE_SESSION: {
        uint32_t Id = WaylandUint(Connection, M);
        WaylandObject(Connection, M, Object_CaptureSource);
        uint32_t Options = WaylandUint(Connection, M);
        if (!WaylandEndRequest(Connection, M))
            break;

        if (Options & ~(uint32_t)CAPTURE_MANAGER_PAINT_CURSORS) {
            WaylandError(Connection, M->Object, CAPTURE_MANAGER_ERROR_INVALID_OPTION, "invalid options");
            break;
        }

        uint32_t Slot = 0;
        while (Slot < MAX_CAPTURE_SESSIONS && App->CaptureSessions[Slot].Connection)
            ++Slot;

        if (Slot == MAX_CAPTURE_SESSIONS) {
            CaptureCreateStopped(Connection, Version, Id);
            break;
        }

        capture_session* Session = &App->CaptureSessions[Slot];
        if (!WaylandCreate(Connection, Id, Object_CaptureSession, Version, Session))
            break;

        Session->Connection = Connection;
        Session->Id = (uint16_t)Id;
        Session->Cursor = Options & CAPTURE_MANAGER_PAINT_CURSORS;
        CaptureSendConstraints(Session);
    } break;

    case CAPTURE_MANAGER_CREATE_POINTER_CURSOR_SESSION: {
        uint32_t Id = WaylandUint(Connection, M);
        WaylandObject(Connection, M, Object_CaptureSource);
        WaylandObject(Connection, M, Object_Pointer);
        if (WaylandEndRequest(Connection, M))
            WaylandCreate(Connection, Id, Object_CursorSession, Version, nullptr);
    } break;

    case CAPTURE_MANAGER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
CursorSessionRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CURSOR_SESSION_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case CURSOR_SESSION_GET_CAPTURE_SESSION: {
        uint32_t Id = WaylandUint(Connection, M);
        if (!WaylandEndRequest(Connection, M))
            break;

        if (WaylandData(Connection, M->Object)) {
            WaylandError(Connection, M->Object, CURSOR_SESSION_ERROR_DUPLICATE_SESSION, "session exists");
            break;
        }

        WaylandSetData(Connection, M->Object, Connection);
        CaptureCreateStopped(Connection, WaylandVersion(Connection, M->Object), Id);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ScreenSourceManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case SCREEN_SOURCE_MANAGER_CREATE_SOURCE: {
        uint32_t Id = WaylandUint(Connection, M);
        WaylandObject(Connection, M, Object_Screen);
        if (WaylandEndRequest(Connection, M))
            WaylandCreate(Connection, Id, Object_CaptureSource, WaylandVersion(Connection, M->Object), nullptr);
    } break;

    case SCREEN_SOURCE_MANAGER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}
