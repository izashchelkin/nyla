#define GAMEPAD_MAX_COUNT 4
#define GAMEPAD_BUTTON_COUNT 16
#define GAMEPAD_TRIGGER_THRESHOLD 0.5f

enum gamepad_button : uint32_t
{
    GamepadButton_South = 1u << 0,
    GamepadButton_East = 1u << 1,
    GamepadButton_West = 1u << 2,
    GamepadButton_North = 1u << 3,
    GamepadButton_DpadUp = 1u << 4,
    GamepadButton_DpadDown = 1u << 5,
    GamepadButton_DpadLeft = 1u << 6,
    GamepadButton_DpadRight = 1u << 7,
    GamepadButton_LeftShoulder = 1u << 8,
    GamepadButton_RightShoulder = 1u << 9,
    GamepadButton_LeftStick = 1u << 10,
    GamepadButton_RightStick = 1u << 11,
    GamepadButton_Menu = 1u << 12,
    GamepadButton_View = 1u << 13,
    GamepadButton_LeftTrigger = 1u << 14,
    GamepadButton_RightTrigger = 1u << 15,
};

struct gamepad_state
{
    float2   LeftStick;
    float2   RightStick;
    uint32_t Buttons;
};

static float2
GetGamepadStick(float2 Value, float Deadzone)
{
    float Magnitude = LenFv2(Value);
    if (Magnitude <= Deadzone)
        return float2{};

    float Scale = (MinF32(Magnitude, 1.0f) - Deadzone) / (1.0f - Deadzone);

    return Value * (Scale / Magnitude);
}

static void
GamepadSetButton(gamepad_state* State, gamepad_button Button, bool Down)
{
    if (Down)
        State->Buttons |= Button;
}

static void
ApplyGamepadDeadzones(gamepad_state* State)
{
    State->LeftStick = GetGamepadStick(State->LeftStick, 7849.0f / 32767.0f);
    State->RightStick = GetGamepadStick(State->RightStick, 8689.0f / 32767.0f);
}
