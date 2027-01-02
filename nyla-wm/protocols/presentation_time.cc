static uint64_t
PresentClockNs()
{
    timespec Now{};
    clock_gettime(CLOCK_MONOTONIC, &Now);

    return (uint64_t)Now.tv_sec * 1000000000ull + (uint64_t)Now.tv_nsec;
}

static void
SendPresented(surface_window* Window, uint32_t Content, uint64_t Ns, uint32_t Frame)
{
    uint64_t Seconds = Ns / 1000000000ull;
    uint32_t Refresh = App->Screen.Refresh ? (uint32_t)(1000000000000ull / App->Screen.Refresh) : 0;
    connection* Connection = Window->Connection;
    uint8_t Kept = 0;
    wayland_buffer* Cmd = &App->WaylandCmd;
    for (uint32_t i = 0; i < Window->FeedbackCount; ++i) {
        uint32_t Id = Window->Feedbacks[i];
        uint32_t Committed = (uint32_t)(uintptr_t)WaylandData(Connection, Id);
        if ((int32_t)(Committed - Content) > 0) {
            Window->Feedbacks[Kept++] = (uint16_t)Id;
            continue;
        }

        if (Committed == Content) {
            for (uint32_t Screen = 0; (Screen = WaylandNextOf(Connection, Object_Screen, Screen));) {
                WAYLAND_PUSH(Cmd, Id, FEEDBACK_SYNC_OUTPUT, WIRE_UINT(Screen));
                WaylandSubmit(Connection, Cmd);
            }

            WAYLAND_PUSH(Cmd, Id, FEEDBACK_PRESENTED, WIRE_UINT((uint32_t)(Seconds >> 32)),
                         WIRE_UINT((uint32_t)Seconds), WIRE_UINT((uint32_t)(Ns % 1000000000ull)),
                         WIRE_UINT(Refresh), WIRE_UINT(0), WIRE_UINT(Frame), WIRE_UINT(0));
        } else {
            WAYLAND_PUSH(Cmd, Id, FEEDBACK_DISCARDED);
        }

        WaylandSubmit(Connection, Cmd);
        WaylandRemove(Connection, Id);
    }

    Window->FeedbackCount = Kept;
}

static void
PresentationFeedback(connection* Connection, uint32_t ObjectId, uint32_t WindowId, uint32_t Id)
{
    surface_window* Window = WindowFromObject(Connection, WindowId);
    if (Window->PendingFeedbackCount == MAX_FRAME_CALLBACKS) {
        WaylandNoMemory(Connection);
        return;
    }

    if (WaylandCreate(Connection, Id, Object_Feedback, 1, nullptr))
        Window->PendingFeedbacks[Window->PendingFeedbackCount++] = (uint16_t)Id;
}

static void
BindPresentation(connection* Connection, uint32_t ObjectId)
{
    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, ObjectId, PRESENTATION_CLOCK_ID, WIRE_UINT(CLOCK_MONOTONIC));
    WaylandSubmit(Connection, Cmd);
}

static void
PresentationRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case PRESENTATION_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case PRESENTATION_FEEDBACK: {
        uint32_t WindowId = WaylandObject(Connection, M, Object_Window);
        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            PresentationFeedback(Connection, M->Object, WindowId, Id);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}
