static void
SendLogicalScreenState(connection* Connection, uint32_t ObjectId)
{
    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, ObjectId, LOGICAL_SCREEN_LOGICAL_POSITION, WIRE_INT(0), WIRE_INT(0));
    WAYLAND_PUSH(Cmd, ObjectId, LOGICAL_SCREEN_LOGICAL_SIZE, WIRE_INT((int32_t)App->LogicalWidth),
                 WIRE_INT((int32_t)App->LogicalHeight));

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

    wayland_buffer* Cmd = &App->WaylandCmd;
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
