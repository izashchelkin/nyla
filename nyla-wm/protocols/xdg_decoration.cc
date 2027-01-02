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
