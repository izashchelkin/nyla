static void
ControlDeviceSet(connection* Connection, uint32_t Device, uint32_t Kind, uint32_t SourceId)
{
    data_source* Source = SourceId ? (data_source*)WaylandData(Connection, SourceId) : nullptr;
    if (Source && Source->Set) {
        WaylandError(Connection, Device, CONTROL_DEVICE_ERROR_USED_SOURCE, "source already used");
        return;
    }

    SelectionReplace(Kind, Source);
}

static void
ControlDeviceSetSelection(connection* Connection, uint32_t ObjectId, uint32_t Source)
{
    ControlDeviceSet(Connection, ObjectId, Selection_Clipboard, Source);
}

static void
ControlDeviceSetPrimary(connection* Connection, uint32_t ObjectId, uint32_t Source)
{
    ControlDeviceSet(Connection, ObjectId, Selection_Primary, Source);
}

static void
ControlOfferRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CONTROL_OFFER_RECEIVE: {
        char* Mime = WaylandString(Connection, M);
        int Fd = WaylandFd(Connection, M);
        if (!WaylandEndRequest(Connection, M)) {
            if (Fd >= 0)
                IoUringClose(Fd);

            return;
        }

        OfferReceive(Connection, M->Object, Mime, Fd);
    } break;

    case CONTROL_OFFER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ControlDeviceRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CONTROL_DEVICE_SET_SELECTION: {
        uint32_t Source = WaylandObjectOrNull(Connection, M, Object_ControlSource);
        if (WaylandEndRequest(Connection, M))
            ControlDeviceSetSelection(Connection, M->Object, Source);
    } break;

    case CONTROL_DEVICE_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case CONTROL_DEVICE_SET_PRIMARY_SELECTION: {
        if (!WaylandRequireVersion(Connection, M, 2))
            return;

        uint32_t Source = WaylandObjectOrNull(Connection, M, Object_ControlSource);
        if (WaylandEndRequest(Connection, M))
            ControlDeviceSetPrimary(Connection, M->Object, Source);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ControlSourceRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CONTROL_SOURCE_OFFER: {
        char* Mime = WaylandString(Connection, M);
        if (WaylandEndRequest(Connection, M))
            SourceOffer(Connection, M->Object, Mime);
    } break;

    case CONTROL_SOURCE_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroySource(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ControlManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CONTROL_MANAGER_CREATE_DATA_SOURCE: {
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            SelectionCreateSource(Connection, M->Object, Id, SourceProtocol_Control);
    } break;

    case CONTROL_MANAGER_GET_DATA_DEVICE: {
        uint32_t Id = WaylandUint(Connection, M);
        WaylandObject(Connection, M, Object_Input);
        if (WaylandEndRequest(Connection, M))
            SelectionGetDevice(Connection, M->Object, Id, SourceProtocol_Control);
    } break;

    case CONTROL_MANAGER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}
