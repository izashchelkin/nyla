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
