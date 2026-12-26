struct gamepad_platform
{
    gamepad_state States[GAMEPAD_MAX_COUNT];
    GCController* Controllers[GAMEPAD_MAX_COUNT];
};

static gamepad_platform* GamepadBackend;

static uint32_t
GamepadBackendScan()
{
    @autoreleasepool {
        uint32_t changed = 0;
        NSArray<GCController*>* controllers = [GCController controllers];

        for (uint32_t i = 0; i < GAMEPAD_MAX_COUNT; ++i) {
            GCController* controller = GamepadBackend->Controllers[i];
            if (controller && ![controllers containsObject:controller]) {
                [controller release];
                GamepadBackend->Controllers[i] = nil;
                changed |= 1u << i;
            }
        }

        for (GCController* controller in controllers) {
            if (!controller.extendedGamepad)
                continue;

            uint32_t freeIndex = GAMEPAD_MAX_COUNT;
            bool assigned = false;

            for (uint32_t i = 0; i < GAMEPAD_MAX_COUNT; ++i) {
                if (GamepadBackend->Controllers[i] == controller)
                    assigned = true;

                if (!GamepadBackend->Controllers[i] && freeIndex == GAMEPAD_MAX_COUNT)
                    freeIndex = i;
            }

            if (!assigned && freeIndex < GAMEPAD_MAX_COUNT) {
                GamepadBackend->Controllers[freeIndex] = [controller retain];
                changed |= 1u << freeIndex;
            }
        }

        return changed;
    }
}

static bool
GamepadBackendUpdate(uint32_t index, gamepad_state* out)
{
    @autoreleasepool {
        GCController* controller = GamepadBackend->Controllers[index];
        if (!controller)
            return false;

        GCExtendedGamepad* pad = [controller capture].extendedGamepad;
        out->LeftStick = float2{pad.leftThumbstick.xAxis.value, pad.leftThumbstick.yAxis.value};
        out->RightStick = float2{pad.rightThumbstick.xAxis.value, pad.rightThumbstick.yAxis.value};
        GamepadSetButton(out, GamepadButton_LeftTrigger, pad.leftTrigger.value >= GAMEPAD_TRIGGER_THRESHOLD);
        GamepadSetButton(out, GamepadButton_RightTrigger, pad.rightTrigger.value >= GAMEPAD_TRIGGER_THRESHOLD);
        GamepadSetButton(out, GamepadButton_South, pad.buttonA.pressed);
        GamepadSetButton(out, GamepadButton_East, pad.buttonB.pressed);
        GamepadSetButton(out, GamepadButton_West, pad.buttonX.pressed);
        GamepadSetButton(out, GamepadButton_North, pad.buttonY.pressed);
        GamepadSetButton(out, GamepadButton_DpadUp, pad.dpad.up.pressed);
        GamepadSetButton(out, GamepadButton_DpadDown, pad.dpad.down.pressed);
        GamepadSetButton(out, GamepadButton_DpadLeft, pad.dpad.left.pressed);
        GamepadSetButton(out, GamepadButton_DpadRight, pad.dpad.right.pressed);
        GamepadSetButton(out, GamepadButton_LeftShoulder, pad.leftShoulder.pressed);
        GamepadSetButton(out, GamepadButton_RightShoulder, pad.rightShoulder.pressed);
        GamepadSetButton(out, GamepadButton_LeftStick, pad.leftThumbstickButton.pressed);
        GamepadSetButton(out, GamepadButton_RightStick, pad.rightThumbstickButton.pressed);
        GamepadSetButton(out, GamepadButton_Menu, pad.buttonMenu.pressed);
        GamepadSetButton(out, GamepadButton_View, pad.buttonOptions.pressed);

        return true;
    }
}
