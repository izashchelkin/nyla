static bool
BackendPickerKey(frontend* App, key Key, bool Ctrl)
{
    backend_picker* P = &App->BackendPicker;
    session_picker* SessionPicker = &App->SessionPicker;
    session_state* W = &App->SessionState;

    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;

    if (Ctrl && Key == Key_G) {
        P->Error[0] = 0;

        if (P->Flags & BACKEND_PICKER_CREATING) {
            P->Flags &= ~(BACKEND_PICKER_CREATING);
        } else {
            P->Flags &= ~(BACKEND_PICKER_OPEN);
            SET_FLAG(SessionPicker->Flags, SESSION_PICKER_OPEN, !(W->Flags & SESSION_READY));
        }
    } else if (P->Flags & BACKEND_PICKER_CREATING) {
        if (Key == Key_Backspace) {
            uint32_t Size = (uint32_t)strlen(P->Name);
            if (Size)
                P->Name[Size - 1] = 0;

            P->Error[0] = 0;
        } else if (Key == Key_Enter) {
            bool Valid = ProfileNameValid(P->Name) && P->Count < PROFILE_CAPACITY;

            for (uint32_t i = 0; i < P->Count; ++i)
                Valid &= strcmp(P->Items[i].Name, P->Name) != 0;

            backend_profile Profile{};

            if (Valid && CreateProfile(P->Store, P->Name, &Profile)) {
                P->Items[P->Count++] = Profile;
                ProfileSwitch(App, P->Count - 1, true);
            } else {
                snprintf(P->Error, PICKER_ERROR_CAPACITY, "Cannot create backend: name in use or storage unavailable");
            }
        } else {
            return !TextKey(Key) || Ctrl || App->Input.Keys[Key_LeftAlt] || App->Input.Keys[Key_RightAlt];
        }
    } else if (!Ctrl && Key == Key_C) {
        P->Flags |= BACKEND_PICKER_CREATING;
        P->Name[0] = P->Error[0] = 0;
    } else if (Ctrl && (Key == Key_N || Key == Key_P) && P->Count) {
        P->Choice = Key == Key_P ? (P->Choice + P->Count - 1) % P->Count : (P->Choice + 1) % P->Count;
    } else if (Key == Key_Enter) {
        ProfileSwitch(App, P->Choice, false);
    }

    return true;
}

static void
OpenBackendPicker(frontend* App)
{
    backend_picker* P = &App->BackendPicker;

    RefreshProfiles(P->Store, P->Items, &P->Count, PROFILE_CAPACITY);
    P->Flags |= BACKEND_PICKER_OPEN;
    P->Flags &= ~(BACKEND_PICKER_CREATING);
    P->Error[0] = 0;
    P->Choice = P->Current;
    App->SessionState.Flags &= ~(SESSION_RESIZE_WANTED);
    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
}

static bool
ApplySettings(frontend* App)
{
    settings_picker* P = &App->SettingsPicker;
    switch (P->Page) {
    case SETTINGS_PAGE_RENDERING: {
        return SetRendering(App, P->Choice);
    } break;

    case SETTINGS_PAGE_SCALE: {
        return SetScaling(App, P->Choice);
    } break;

    case SETTINGS_PAGE_THEME: {
        return SetTheme(App, P->Choice);
    } break;

    case SETTINGS_PAGE_FONT: {
        return SetFamily(App, P->Choice);
    } break;

    default: {
        DASSERT(false);
        return false;
    } break;
    }
}

static void
OpenSettingsPicker(frontend* App, uint32_t Page)
{
    settings_picker* P = &App->SettingsPicker;
    P->Flags = SETTINGS_PICKER_OPEN;
    P->Page = (uint8_t)Page;
    P->Choice = (uint8_t)SettingsCurrent(App);
    if (Page == SETTINGS_PAGE_THEME)
        P->Themes = ThemesAvailable(&App->Scratch);

    App->SessionState.Flags &= ~(SESSION_RESIZE_WANTED);
    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
}

static bool
SettingsPickerKey(frontend* App, key Key, bool Ctrl)
{
    settings_picker* P = &App->SettingsPicker;
    uint32_t Count = SettingsCount(P);

    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;

    if (Ctrl && Key == Key_G) {
        P->Flags = 0;
        SET_FLAG(App->SessionPicker.Flags, SESSION_PICKER_OPEN, !(App->SessionState.Flags & SESSION_READY));
        RequestViewResize(App);
    } else if (Ctrl && Key == Key_Q) {
        OpenSettingsPicker(App, (P->Page + 1) % SETTINGS_PAGE_COUNT);
    } else if ((Key == Key_N || Key == Key_P) && Count) {
        P->Choice = (uint8_t)(Key == Key_P ? (P->Choice + Count - 1) % Count : (P->Choice + 1) % Count);
        P->Flags &= ~(SETTINGS_PICKER_MISSING);
    } else if (Key == Key_Enter) {
        bool Applied = SettingsAvailable(App, P->Choice) && ApplySettings(App);
        SET_FLAG(P->Flags, SETTINGS_PICKER_MISSING, !Applied);
    }

    return true;
}

static bool
SessionPickerKey(frontend* App, key Key, bool Ctrl)
{
    session_picker* SessionPicker = &App->SessionPicker;
    session_state* W = &App->SessionState;

    if (SessionPicker->Flags & SESSION_PICKER_KILL_PENDING) {
        if (!Ctrl && Key == Key_Y) {
            W->KillWanted = SessionPicker->KillTarget;
            SessionPicker->Flags &= ~(SESSION_PICKER_KILL_PENDING | SESSION_PICKER_OPEN);
        } else if (Key == Key_N || (Ctrl && Key == Key_G)) {
            SessionPicker->Flags &= ~(SESSION_PICKER_KILL_PENDING);
        }

        App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;

        return true;
    }

    if (!Ctrl && Key == Key_X && W->SessionCount) {
        SessionPicker->Flags |= SESSION_PICKER_KILL_PENDING;
        SessionPicker->KillTarget = W->Sessions[SessionPicker->Choice].Id;
    } else if (Ctrl && Key == Key_G && ((W->Flags & SESSION_READY) != 0)) {
        SessionPicker->Flags &= ~(SESSION_PICKER_OPEN);
    } else if ((Key == Key_N || Key == Key_P) && W->SessionCount) {
        SelectSession(App, Key == Key_P ? (SessionPicker->Choice + W->SessionCount - 1) % W->SessionCount : (SessionPicker->Choice + 1) % W->SessionCount);

        if (!Ctrl) {
            SessionPicker->Flags &= ~(SESSION_PICKER_OPEN);
            RequestViewResize(App);
        }
    } else if (Key == Key_Enter && W->SessionCount) {
        SelectSession(App, SessionPicker->Choice);
        SessionPicker->Flags &= ~(SESSION_PICKER_OPEN);
        RequestViewResize(App);
    } else if (Ctrl && Key == Key_C && W->SessionCount) {
        App->Clipboard.PidSessionId = W->Sessions[SessionPicker->Choice].Id;
        App->Clipboard.Flags |= CLIPBOARD_PID_WANTED;

        if ((W->Flags & SESSION_READY) != 0)
            SessionPicker->Flags &= ~(SESSION_PICKER_OPEN);
    } else if (!Ctrl && Key == Key_C) {
        W->Flags |= SESSION_CREATE_WANTED;
        SessionPicker->Flags &= ~(SESSION_PICKER_OPEN);
        W->Flags |= SESSION_SYNCING;

        if (!ConnectionConnected(&App->Connection))
            W->ConnectUntil = GetMonoTimeMicros() + 5000000;
    }

    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;

    return true;
}
