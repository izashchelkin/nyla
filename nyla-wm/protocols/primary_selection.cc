static void
PrimaryDeviceSetSelection(connection* Connection, uint32_t ObjectId, uint32_t Source, uint32_t Serial)
{
    SelectionSet(Connection, Selection_Primary, Source, Serial);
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
