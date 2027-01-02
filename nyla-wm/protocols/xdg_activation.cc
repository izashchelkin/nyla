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
        if (Client && Client != ActiveClient() && !strcmp(Client->AppId, "emacs")) {
            LayoutActivate(&App->Layout, ClientId(Client));
            LayoutChanged(false);
        }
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

        wayland_buffer* Cmd = &App->WaylandCmd;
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
