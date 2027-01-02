static void
InputScanDevices()
{
    DIR* Directory = App->InputSuspended ? nullptr : opendir(INPUT_DIRECTORY);
    if (!Directory)
        return;

    while (dirent* Entry = readdir(Directory)) {
        bool Known = false;
        for (uint32_t i = 0; i < COUNT(App->InputDevices); ++i)
            Known |= !strcmp(App->InputDevices[i].Name, Entry->d_name);

        char Path[300];
        snprintf(Path, sizeof(Path), "%s/%s", INPUT_DIRECTORY, Entry->d_name);
        if (Known || strncmp(Entry->d_name, "event", 5) != 0 || access(Path, R_OK | W_OK) != 0)
            continue;

        libinput_path_add_device(App->Libinput, Path);
    }

    closedir(Directory);
}

static void
InputDispatch()
{
    libinput_dispatch(App->Libinput);

    while (libinput_event* Event = libinput_get_event(App->Libinput)) {
        libinput_event_type Type = libinput_event_get_type(Event);

        switch (Type) {
        case LIBINPUT_EVENT_DEVICE_ADDED: {
            libinput_device* Device = libinput_event_get_device(Event);
            const char* Name = libinput_device_get_sysname(Device);
            input_device* Slot = nullptr;

            for (uint32_t i = 0; i < COUNT(App->InputDevices); ++i) {
                input_device* Entry = &App->InputDevices[i];
                if (!strcmp(Entry->Name, Name)) {
                    Slot = Entry;
                    break;
                }

                if (!Entry->Name[0] && !Slot)
                    Slot = Entry;
            }

            if (Slot) {
                snprintf(Slot->Name, sizeof(Slot->Name), "%s", Name);
                Slot->Device = Device;
            }
        } break;

        case LIBINPUT_EVENT_DEVICE_REMOVED: {
            libinput_device* Device = libinput_event_get_device(Event);

            for (uint32_t i = 0; i < COUNT(App->InputDevices); ++i) {
                if (App->InputDevices[i].Device == Device)
                    App->InputDevices[i] = input_device{};
            }
        } break;

        case LIBINPUT_EVENT_KEYBOARD_KEY: {
            libinput_event_keyboard* KeyEvent = libinput_event_get_keyboard_event(Event);
            bool Pressed = libinput_event_keyboard_get_key_state(KeyEvent) == LIBINPUT_KEY_STATE_PRESSED;
            uint32_t Count = libinput_event_keyboard_get_seat_key_count(KeyEvent);
            uint32_t Time = libinput_event_keyboard_get_time(KeyEvent);
            if (Count == (Pressed ? 1u : 0u))
                KeyboardKey(libinput_event_keyboard_get_key(KeyEvent), Pressed, Time);
        } break;

        case LIBINPUT_EVENT_POINTER_MOTION: {
            libinput_event_pointer* PointerEvent = libinput_event_get_pointer_event(Event);
            double Scale = 120.0 / MAX(ScreenScale(&App->Screen), 120u);
            double X = App->Pointer.X + libinput_event_pointer_get_dx(PointerEvent) * Scale;
            double Y = App->Pointer.Y + libinput_event_pointer_get_dy(PointerEvent) * Scale;
            PointerMoveTo(X, Y, libinput_event_pointer_get_time(PointerEvent));
        } break;

        case LIBINPUT_EVENT_POINTER_MOTION_ABSOLUTE: {
            libinput_event_pointer* PointerEvent = libinput_event_get_pointer_event(Event);
            double X = libinput_event_pointer_get_absolute_x_transformed(PointerEvent, App->LogicalWidth);
            double Y = libinput_event_pointer_get_absolute_y_transformed(PointerEvent, App->LogicalHeight);
            PointerMoveTo(X, Y, libinput_event_pointer_get_time(PointerEvent));
        } break;

        case LIBINPUT_EVENT_POINTER_BUTTON: {
            libinput_event_pointer* PointerEvent = libinput_event_get_pointer_event(Event);
            bool Pressed = libinput_event_pointer_get_button_state(PointerEvent) == LIBINPUT_BUTTON_STATE_PRESSED;
            uint32_t Count = libinput_event_pointer_get_seat_button_count(PointerEvent);
            uint32_t Time = libinput_event_pointer_get_time(PointerEvent);
            if (Count == (Pressed ? 1u : 0u))
                PointerButton(libinput_event_pointer_get_button(PointerEvent), Pressed, Time);
        } break;

        case LIBINPUT_EVENT_POINTER_SCROLL_WHEEL:
        case LIBINPUT_EVENT_POINTER_SCROLL_FINGER:
        case LIBINPUT_EVENT_POINTER_SCROLL_CONTINUOUS: {
            surface_window* Target = WindowFromHandle(App->Pointer.Focus);
            if (App->InputSuspended || !Target)
                break;

            libinput_event_pointer* PointerEvent = libinput_event_get_pointer_event(Event);
            libinput_pointer_axis Axes[2]{LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL,
                                         LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL};
            bool Wheel = Type == LIBINPUT_EVENT_POINTER_SCROLL_WHEEL;
            uint32_t Source = Wheel ? POINTER_AXIS_SOURCE_WHEEL : POINTER_AXIS_SOURCE_CONTINUOUS;
            double Values[2]{};
            int32_t Steps[2]{};
            bool Has[2]{};

            if (Type == LIBINPUT_EVENT_POINTER_SCROLL_FINGER)
                Source = POINTER_AXIS_SOURCE_FINGER;

            for (uint32_t Axis = 0; Axis < 2; ++Axis) {
                Has[Axis] = libinput_event_pointer_has_axis(PointerEvent, Axes[Axis]);
                if (!Has[Axis])
                    continue;

                Values[Axis] = libinput_event_pointer_get_scroll_value(PointerEvent, Axes[Axis]);
                if (Wheel)
                    Steps[Axis] = (int32_t)libinput_event_pointer_get_scroll_value_v120(PointerEvent, Axes[Axis]);
            }

            uint32_t Time = libinput_event_pointer_get_time(PointerEvent);
            connection* Connection = Target->Connection;

            wayland_buffer* Cmd = &App->WaylandCmd;
            for (uint32_t ObjectId = 0; (ObjectId = WaylandNextOf(Connection, Object_Pointer, ObjectId));) {
                int32_t Version = WaylandVersion(Connection, ObjectId);
                if (Version >= POINTER_AXIS_SOURCE_SINCE)
                    WAYLAND_PUSH(Cmd, ObjectId, POINTER_AXIS_SOURCE, WIRE_UINT(Source));

                for (uint32_t Axis = 0; Axis < 2; ++Axis) {
                    if (!Has[Axis])
                        continue;

                    if (Version >= POINTER_AXIS_RELATIVE_DIRECTION_SINCE)
                        WAYLAND_PUSH(Cmd, ObjectId, POINTER_AXIS_RELATIVE_DIRECTION, WIRE_UINT(Axis),
                                     WIRE_UINT(POINTER_AXIS_RELATIVE_DIRECTION_IDENTICAL));

                    if (Wheel && Version >= POINTER_AXIS_VALUE120_SINCE) {
                        WAYLAND_PUSH(Cmd, ObjectId, POINTER_AXIS_VALUE120, WIRE_UINT(Axis), WIRE_INT(Steps[Axis]));
                    } else if (Wheel && Steps[Axis] / 120 && Version >= POINTER_AXIS_DISCRETE_SINCE) {
                        WAYLAND_PUSH(Cmd, ObjectId, POINTER_AXIS_DISCRETE, WIRE_UINT(Axis),
                                     WIRE_INT(Steps[Axis] / 120));
                    }

                    if (Values[Axis] == 0 && !Wheel) {
                        if (Version >= POINTER_AXIS_STOP_SINCE)
                            WAYLAND_PUSH(Cmd, ObjectId, POINTER_AXIS_STOP, WIRE_UINT(Time), WIRE_UINT(Axis));

                        continue;
                    }

                    WAYLAND_PUSH(Cmd, ObjectId, POINTER_AXIS, WIRE_UINT(Time), WIRE_UINT(Axis),
                                 WIRE_FIXED(Values[Axis]));
                }

                PointerFrame(Connection, Cmd, ObjectId);

                WaylandSubmit(Connection, Cmd);
            }
        } break;

        default: {
        } break;
        }

        libinput_event_destroy(Event);
    }

    if (App->Kms.SwitchVt) {
        if (ioctl(STDIN_FILENO, VT_ACTIVATE, App->Kms.SwitchVt) != 0)
            LOG("nyla-wm: cannot switch to VT %u: %s", App->Kms.SwitchVt, strerror(errno));

        App->Kms.SwitchVt = 0;
    }
}

static void
InputDirectoryChanged()
{
    char Buffer[4096];
    while (read(App->InputInotify, Buffer, sizeof(Buffer)) > 0)
        continue;

    InputScanDevices();
    InputDispatch();
}

static void
InputSetSuspended(bool Suspended)
{
    App->InputSuspended = Suspended;
    App->Pointer.Dirty = true;
    App->Keyboard.RepeatKey = 0;
    App->Keyboard.RepeatAt = 0;

    if (Suspended) {
        App->Pointer.ButtonsDown = 0;

        xkb_state_unref(App->Keyboard.State);
        App->Keyboard.State = xkb_state_new(App->Keyboard.Keymap);
        ASSERT_ALWAYS(App->Keyboard.State);

        App->Keyboard.PressedCount = 0;
        memset(App->Keyboard.Consumed, 0, sizeof(App->Keyboard.Consumed));
        KeyboardUpdateModifiers();
    }

    if (Suspended) {
        libinput_suspend(App->Libinput);
    } else {
        libinput_resume(App->Libinput);
        InputDispatch();
        InputScanDevices();
    }

    InputDispatch();
}

static int
OpenRestricted(const char* Path, int Flags, void* Data)
{
    int Fd = open(Path, Flags | O_CLOEXEC);

    return Fd < 0 ? -errno : Fd;
}

static void
CloseRestricted(int Fd, void* Data)
{
    IoUringClose(Fd);
}

static libinput_interface InputInterface{OpenRestricted, CloseRestricted};

static void
InputOpenDevices()
{
    App->Libinput = libinput_path_create_context(&InputInterface, nullptr);
    ASSERT_ALWAYS(App->Libinput);

    InputScanDevices();
    InputDispatch();

    uint32_t Keyboards = 0;
    for (uint32_t i = 0; i < COUNT(App->InputDevices); ++i) {
        libinput_device* Device = App->InputDevices[i].Device;
        if (Device && libinput_device_has_capability(Device, LIBINPUT_DEVICE_CAP_KEYBOARD))
            ++Keyboards;
    }

    ASSERT_ALWAYS(Keyboards, "cannot open a keyboard in %s; join the input group and log in again", INPUT_DIRECTORY);

    App->InputInotify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    ASSERT_ALWAYS(App->InputInotify >= 0);
    ASSERT_ALWAYS(inotify_add_watch(App->InputInotify, INPUT_DIRECTORY, IN_CREATE | IN_ATTRIB) >= 0);
}
