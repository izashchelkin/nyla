static uint8_t CursorShapePictures[] = {
    CursorPicture_Arrow,
    CursorPicture_Arrow,
    CursorPicture_Arrow,
    CursorPicture_Help,
    CursorPicture_Hand,
    CursorPicture_Progress,
    CursorPicture_Wait,
    CursorPicture_Cross,
    CursorPicture_Cross,
    CursorPicture_Text,
    CursorPicture_VerticalText,
    CursorPicture_Arrow,
    CursorPicture_Copy,
    CursorPicture_Move,
    CursorPicture_NotAllowed,
    CursorPicture_NotAllowed,
    CursorPicture_Grab,
    CursorPicture_Grabbing,
    CursorPicture_ResizeHorizontal,
    CursorPicture_ResizeVertical,
    CursorPicture_ResizeRising,
    CursorPicture_ResizeFalling,
    CursorPicture_ResizeVertical,
    CursorPicture_ResizeFalling,
    CursorPicture_ResizeRising,
    CursorPicture_ResizeHorizontal,
    CursorPicture_ResizeHorizontal,
    CursorPicture_ResizeVertical,
    CursorPicture_ResizeRising,
    CursorPicture_ResizeFalling,
    CursorPicture_Column,
    CursorPicture_Row,
    CursorPicture_Move,
    CursorPicture_ZoomIn,
    CursorPicture_ZoomOut,
};

static_assert(COUNT(CursorShapePictures) == CURSOR_SHAPE_LAST + 1);

static void
CursorShapeSet(connection* Connection, uint32_t ObjectId, uint32_t Shape)
{
    if (!Shape || Shape > CURSOR_SHAPE_LAST) {
        WaylandError(Connection, ObjectId, CURSOR_SHAPE_DEVICE_ERROR_INVALID_SHAPE, "invalid shape %u", Shape);
        return;
    }

    surface_window* Focus = WindowFromHandle(App->Pointer.Focus);
    if (Focus && Focus->Connection == Connection)
        PointerWriteCursor(0, CursorShapePictures[Shape], 0, 0, false);
}

static void
CursorShapeDeviceRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CURSOR_SHAPE_DEVICE_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case CURSOR_SHAPE_DEVICE_SET_SHAPE: {
        WaylandUint(Connection, M);
        uint32_t Shape = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            CursorShapeSet(Connection, M->Object, Shape);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
CursorShapeManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case CURSOR_SHAPE_MANAGER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case CURSOR_SHAPE_MANAGER_GET_POINTER: {
        uint32_t Id = WaylandUint(Connection, M);
        WaylandObject(Connection, M, Object_Pointer);
        if (WaylandEndRequest(Connection, M))
            WaylandCreate(Connection, Id, Object_CursorShapeDevice, 1, nullptr);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}
