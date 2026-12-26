struct gamepad_platform
{
    gamepad_state States[GAMEPAD_MAX_COUNT];
    gamepad_state Inputs[GAMEPAD_MAX_COUNT];
    bool          Connected[GAMEPAD_MAX_COUNT];
};

static gamepad_platform* GamepadBackend;

static uint32_t
GamepadBackendScan()
{
    return 0;
}

static bool
GamepadBackendUpdate(uint32_t Index, gamepad_state* Out)
{
    *Out = GamepadBackend->Inputs[Index];

    return GamepadBackend->Connected[Index];
}
