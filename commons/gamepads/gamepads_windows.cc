struct gamepad_platform
{
    gamepad_state States[GAMEPAD_MAX_COUNT];
};

static gamepad_platform* GamepadBackend;

static uint32_t
GamepadBackendScan()
{
    return 0;
}

static float
GamepadWindowsAxis(int16_t Value)
{
    return (float)Value / (Value < 0 ? 32768.0f : 32767.0f);
}

static bool
GamepadBackendUpdate(uint32_t Index, gamepad_state* Out)
{
    XINPUT_STATE State{};

    if (XInputGetState(Index, &State) != ERROR_SUCCESS)
        return false;

    XINPUT_GAMEPAD* Pad = &State.Gamepad;
    Out->LeftStick = float2{GamepadWindowsAxis(Pad->sThumbLX), GamepadWindowsAxis(Pad->sThumbLY)};
    Out->RightStick = float2{GamepadWindowsAxis(Pad->sThumbRX), GamepadWindowsAxis(Pad->sThumbRY)};
    GamepadSetButton(Out, GamepadButton_LeftTrigger, (float)Pad->bLeftTrigger / 255.0f >= GAMEPAD_TRIGGER_THRESHOLD);
    GamepadSetButton(Out, GamepadButton_RightTrigger, (float)Pad->bRightTrigger / 255.0f >= GAMEPAD_TRIGGER_THRESHOLD);
    GamepadSetButton(Out, GamepadButton_South, (Pad->wButtons & XINPUT_GAMEPAD_A) != 0);
    GamepadSetButton(Out, GamepadButton_East, (Pad->wButtons & XINPUT_GAMEPAD_B) != 0);
    GamepadSetButton(Out, GamepadButton_West, (Pad->wButtons & XINPUT_GAMEPAD_X) != 0);
    GamepadSetButton(Out, GamepadButton_North, (Pad->wButtons & XINPUT_GAMEPAD_Y) != 0);
    GamepadSetButton(Out, GamepadButton_DpadUp, (Pad->wButtons & XINPUT_GAMEPAD_DPAD_UP) != 0);
    GamepadSetButton(Out, GamepadButton_DpadDown, (Pad->wButtons & XINPUT_GAMEPAD_DPAD_DOWN) != 0);
    GamepadSetButton(Out, GamepadButton_DpadLeft, (Pad->wButtons & XINPUT_GAMEPAD_DPAD_LEFT) != 0);
    GamepadSetButton(Out, GamepadButton_DpadRight, (Pad->wButtons & XINPUT_GAMEPAD_DPAD_RIGHT) != 0);
    GamepadSetButton(Out, GamepadButton_LeftShoulder, (Pad->wButtons & XINPUT_GAMEPAD_LEFT_SHOULDER) != 0);
    GamepadSetButton(Out, GamepadButton_RightShoulder, (Pad->wButtons & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0);
    GamepadSetButton(Out, GamepadButton_LeftStick, (Pad->wButtons & XINPUT_GAMEPAD_LEFT_THUMB) != 0);
    GamepadSetButton(Out, GamepadButton_RightStick, (Pad->wButtons & XINPUT_GAMEPAD_RIGHT_THUMB) != 0);
    GamepadSetButton(Out, GamepadButton_Menu, (Pad->wButtons & XINPUT_GAMEPAD_START) != 0);
    GamepadSetButton(Out, GamepadButton_View, (Pad->wButtons & XINPUT_GAMEPAD_BACK) != 0);
    ApplyGamepadDeadzones(Out);

    return true;
}
