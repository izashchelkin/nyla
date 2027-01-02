static void
ServerDecorationManagerCreate(connection* Connection, uint32_t ObjectId, uint32_t Id, uint32_t Window)
{
    if (!WaylandCreate(Connection, Id, Object_KdeDecoration, 1, nullptr))
        return;

    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, Id, KDE_DECORATION_MODE, WIRE_UINT(KDE_DECORATION_MODE_SERVER));
    WaylandSubmit(Connection, Cmd);
}

static void
BindServerDecorationManager(connection* Connection, uint32_t ObjectId)
{
    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, ObjectId, KDE_DECORATION_MANAGER_DEFAULT_MODE, WIRE_UINT(KDE_DECORATION_MODE_SERVER));
    WaylandSubmit(Connection, Cmd);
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
