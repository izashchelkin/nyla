static void
GamepadBootstrap()
{
    if (!GamepadBackend)
        GamepadBackend = PUSH_ALLOC(&PermanentAlloc, gamepad_platform, 1);
}

#if defined(NYLA_HEADLESS)
static void
SetHeadlessGamepad(uint32_t Index, gamepad_state* State)
{
    DASSERT(Index < GAMEPAD_MAX_COUNT);

    GamepadBootstrap();
    GamepadBackend->Inputs[Index] = State ? *State : gamepad_state{};
    GamepadBackend->Connected[Index] = State != nullptr;
}
#endif

static bool
UpdateGamepad(uint32_t Index)
{
    if (Index >= GAMEPAD_MAX_COUNT)
        return false;

    GamepadBootstrap();

    uint32_t Changed = GamepadBackendScan();

    for (uint32_t i = 0; i < GAMEPAD_MAX_COUNT; ++i) {
        if (Changed & (1u << i))
            GamepadBackend->States[i] = gamepad_state{};
    }

    gamepad_state State{};
    bool Connected = GamepadBackendUpdate(Index, &State);
    if (!Connected)
        State = gamepad_state{};

    GamepadBackend->States[Index] = State;

    return Connected;
}

static float2
GetGamepadLeftStick(uint32_t Index)
{
    return GamepadBackend && Index < GAMEPAD_MAX_COUNT ? GamepadBackend->States[Index].LeftStick : float2{};
}

static float2
GetGamepadRightStick(uint32_t Index)
{
    return GamepadBackend && Index < GAMEPAD_MAX_COUNT ? GamepadBackend->States[Index].RightStick : float2{};
}

static uint32_t
GetGamepadButtons(uint32_t Index)
{
    return GamepadBackend && Index < GAMEPAD_MAX_COUNT ? GamepadBackend->States[Index].Buttons : 0;
}

static bool
IsGamepadButtonDown(uint32_t Index, gamepad_button Button)
{
    return (GetGamepadButtons(Index) & Button) != 0;
}
