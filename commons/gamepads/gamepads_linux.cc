struct gamepad_device
{
    int      Handle;
    dev_t    Id;
    bool     Connected;
    uint8_t  Axes[(ABS_CNT + 7) / 8];
    uint16_t RightStickX;
    uint16_t RightStickY;
    uint16_t LeftTrigger;
    uint16_t RightTrigger;
};

struct gamepad_platform
{
    gamepad_state  States[GAMEPAD_MAX_COUNT];
    gamepad_device Devices[GAMEPAD_MAX_COUNT];
    uint64_t       NextScan;
};

static gamepad_platform* GamepadBackend;

static bool
GamepadLinuxBit(const uint8_t* Bits, uint32_t Bit)
{
    return (Bits[Bit / 8] & (1u << (Bit % 8))) != 0;
}

static uint16_t
GamepadLinuxTriggerAxis(const uint8_t* Axes, uint16_t Hat, uint16_t Pedal, uint16_t Legacy)
{
    if (GamepadLinuxBit(Axes, Hat))
        return Hat;

    if (GamepadLinuxBit(Axes, Pedal))
        return Pedal;

    if (Legacy < ABS_CNT && GamepadLinuxBit(Axes, Legacy))
        return Legacy;

    return ABS_CNT;
}

static void
GamepadLinuxMapAxes(gamepad_device* Device)
{
    Device->RightStickX = ABS_CNT;
    Device->RightStickY = ABS_CNT;

    if (GamepadLinuxBit(Device->Axes, ABS_RX) && GamepadLinuxBit(Device->Axes, ABS_RY)) {
        Device->RightStickX = ABS_RX;
        Device->RightStickY = ABS_RY;
    } else if (GamepadLinuxBit(Device->Axes, ABS_Z) && GamepadLinuxBit(Device->Axes, ABS_RZ)) {
        Device->RightStickX = ABS_Z;
        Device->RightStickY = ABS_RZ;
    }

    uint16_t LeftLegacy = Device->RightStickX == ABS_Z ? ABS_CNT : ABS_Z;
    uint16_t RightLegacy = Device->RightStickY == ABS_RZ ? ABS_CNT : ABS_RZ;
    Device->LeftTrigger = GamepadLinuxTriggerAxis(Device->Axes, ABS_HAT2Y, ABS_BRAKE, LeftLegacy);
    Device->RightTrigger = GamepadLinuxTriggerAxis(Device->Axes, ABS_HAT2X, ABS_GAS, RightLegacy);
}

static bool
GamepadLinuxAxis(gamepad_device* Device, uint16_t Code, bool Trigger, float* Out)
{
    *Out = 0.0f;

    if (Code >= ABS_CNT)
        return true;

    if (!GamepadLinuxBit(Device->Axes, Code))
        return true;

    input_absinfo Axis{};

    if (ioctl(Device->Handle, EVIOCGABS(Code), &Axis) < 0)
        return false;

    if (Axis.maximum <= Axis.minimum)
        return true;

    double Value = Axis.value;
    double Minimum = Axis.minimum;
    double Maximum = Axis.maximum;

    if (Trigger) {
        *Out = (float)((Value - Minimum) / (Maximum - Minimum));
    } else {
        double Center = Floor64((Minimum + Maximum + 1.0) * 0.5);
        double Range = Value < Center ? Center - Minimum : Maximum - Center;
        if (Range > 0.0)
            *Out = (float)((Value - Center) / Range);
    }

    return true;
}

static void
GamepadLinuxDisconnect(uint32_t Index)
{
    gamepad_device* Device = &GamepadBackend->Devices[Index];
    if (Device->Connected)
        close(Device->Handle);

    *Device = gamepad_device{};
}

static uint32_t
GamepadBackendScan()
{
    timespec Now;
    int Result = clock_gettime(CLOCK_MONOTONIC, &Now);
    DASSERT(Result == 0);

    uint64_t Time = (uint64_t)Now.tv_sec * 1'000 + (uint64_t)Now.tv_nsec / 1'000'000;
    if (Time < GamepadBackend->NextScan)
        return 0;

    GamepadBackend->NextScan = Time + 250;

    uint32_t Changed = 0;

    for (uint32_t i = 0; i < GAMEPAD_MAX_COUNT; ++i) {
        gamepad_device* Device = &GamepadBackend->Devices[i];
        input_id Id{};

        if (Device->Connected && ioctl(Device->Handle, EVIOCGID, &Id) < 0) {
            GamepadLinuxDisconnect(i);
            Changed |= 1u << i;
        }
    }

    DIR* Directory = opendir("/dev/input");
    if (!Directory)
        return Changed;

    while (dirent* Entry = readdir(Directory)) {
        if (strncmp(Entry->d_name, "event", 5) != 0)
            continue;

        char Path[512];
        snprintf(Path, sizeof(Path), "/dev/input/%s", Entry->d_name);

        struct stat Info;

        if (stat(Path, &Info) < 0)
            continue;

        if (!S_ISCHR(Info.st_mode))
            continue;

        uint32_t FreeIndex = GAMEPAD_MAX_COUNT;
        bool Assigned = false;

        for (uint32_t i = 0; i < GAMEPAD_MAX_COUNT; ++i) {
            gamepad_device* Device = &GamepadBackend->Devices[i];
            if (Device->Connected && Device->Id == Info.st_rdev)
                Assigned = true;

            if (!Device->Connected && FreeIndex == GAMEPAD_MAX_COUNT)
                FreeIndex = i;
        }

        if (FreeIndex == GAMEPAD_MAX_COUNT)
            break;

        if (Assigned)
            continue;

        int Handle = open(Path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (Handle < 0)
            continue;

        uint8_t Keys[(KEY_CNT + 7) / 8];
        memset(Keys, 0, sizeof(Keys));

        gamepad_device Candidate{};

        if (ioctl(Handle, EVIOCGBIT(EV_KEY, sizeof(Keys)), Keys) < 0) {
            close(Handle);
            continue;
        }

        if (!GamepadLinuxBit(Keys, BTN_GAMEPAD)) {
            close(Handle);
            continue;
        }

        if (ioctl(Handle, EVIOCGBIT(EV_ABS, sizeof(Candidate.Axes)), Candidate.Axes) < 0) {
            close(Handle);
            continue;
        }

        if (fstat(Handle, &Info) < 0) {
            close(Handle);
            continue;
        }

        Candidate.Handle = Handle;
        Candidate.Id = Info.st_rdev;
        Candidate.Connected = true;
        GamepadLinuxMapAxes(&Candidate);
        GamepadBackend->Devices[FreeIndex] = Candidate;
        Changed |= 1u << FreeIndex;
    }

    closedir(Directory);

    return Changed;
}

static bool
GamepadBackendUpdate(uint32_t Index, gamepad_state* Out)
{
    gamepad_device* Device = &GamepadBackend->Devices[Index];
    if (!Device->Connected)
        return false;

    if (!GamepadLinuxAxis(Device, ABS_X, false, &Out->LeftStick.x)) {
        GamepadLinuxDisconnect(Index);

        return false;
    }

    if (!GamepadLinuxAxis(Device, ABS_Y, false, &Out->LeftStick.y)) {
        GamepadLinuxDisconnect(Index);

        return false;
    }

    if (!GamepadLinuxAxis(Device, Device->RightStickX, false, &Out->RightStick.x)) {
        GamepadLinuxDisconnect(Index);

        return false;
    }

    if (!GamepadLinuxAxis(Device, Device->RightStickY, false, &Out->RightStick.y)) {
        GamepadLinuxDisconnect(Index);

        return false;
    }

    float LeftTrigger;
    if (!GamepadLinuxAxis(Device, Device->LeftTrigger, true, &LeftTrigger)) {
        GamepadLinuxDisconnect(Index);

        return false;
    }

    float RightTrigger;
    if (!GamepadLinuxAxis(Device, Device->RightTrigger, true, &RightTrigger)) {
        GamepadLinuxDisconnect(Index);

        return false;
    }

    uint8_t Keys[(KEY_CNT + 7) / 8];
    memset(Keys, 0, sizeof(Keys));

    if (ioctl(Device->Handle, EVIOCGKEY(sizeof(Keys)), Keys) < 0) {
        GamepadLinuxDisconnect(Index);

        return false;
    }

    GamepadSetButton(Out, GamepadButton_South, GamepadLinuxBit(Keys, BTN_SOUTH));
    GamepadSetButton(Out, GamepadButton_East, GamepadLinuxBit(Keys, BTN_EAST));
    GamepadSetButton(Out, GamepadButton_West, GamepadLinuxBit(Keys, BTN_WEST));
    GamepadSetButton(Out, GamepadButton_North, GamepadLinuxBit(Keys, BTN_NORTH));
    GamepadSetButton(Out, GamepadButton_DpadUp, GamepadLinuxBit(Keys, BTN_DPAD_UP));
    GamepadSetButton(Out, GamepadButton_DpadDown, GamepadLinuxBit(Keys, BTN_DPAD_DOWN));
    GamepadSetButton(Out, GamepadButton_DpadLeft, GamepadLinuxBit(Keys, BTN_DPAD_LEFT));
    GamepadSetButton(Out, GamepadButton_DpadRight, GamepadLinuxBit(Keys, BTN_DPAD_RIGHT));
    GamepadSetButton(Out, GamepadButton_LeftShoulder, GamepadLinuxBit(Keys, BTN_TL));
    GamepadSetButton(Out, GamepadButton_RightShoulder, GamepadLinuxBit(Keys, BTN_TR));
    GamepadSetButton(Out, GamepadButton_LeftStick, GamepadLinuxBit(Keys, BTN_THUMBL));
    GamepadSetButton(Out, GamepadButton_RightStick, GamepadLinuxBit(Keys, BTN_THUMBR));
    GamepadSetButton(Out, GamepadButton_Menu, GamepadLinuxBit(Keys, BTN_START));
    GamepadSetButton(Out, GamepadButton_View, GamepadLinuxBit(Keys, BTN_SELECT));

    float2 Dpad{};

    if (!GamepadLinuxAxis(Device, ABS_HAT0X, false, &Dpad.x)) {
        GamepadLinuxDisconnect(Index);

        return false;
    }

    if (!GamepadLinuxAxis(Device, ABS_HAT0Y, false, &Dpad.y)) {
        GamepadLinuxDisconnect(Index);

        return false;
    }

    GamepadSetButton(Out, GamepadButton_DpadUp, Dpad.y < -0.5f);
    GamepadSetButton(Out, GamepadButton_DpadDown, Dpad.y > 0.5f);
    GamepadSetButton(Out, GamepadButton_DpadLeft, Dpad.x < -0.5f);
    GamepadSetButton(Out, GamepadButton_DpadRight, Dpad.x > 0.5f);

    if (Device->LeftTrigger == ABS_CNT)
        LeftTrigger = GamepadLinuxBit(Keys, BTN_TL2) ? 1.0f : 0.0f;

    if (Device->RightTrigger == ABS_CNT)
        RightTrigger = GamepadLinuxBit(Keys, BTN_TR2) ? 1.0f : 0.0f;

    GamepadSetButton(Out, GamepadButton_LeftTrigger, LeftTrigger >= GAMEPAD_TRIGGER_THRESHOLD);
    GamepadSetButton(Out, GamepadButton_RightTrigger, RightTrigger >= GAMEPAD_TRIGGER_THRESHOLD);

    Out->LeftStick.y = -Out->LeftStick.y;
    Out->RightStick.y = -Out->RightStick.y;
    ApplyGamepadDeadzones(Out);

    return true;
}
