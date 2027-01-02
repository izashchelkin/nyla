struct ui_slot
{
    uint32_t Index;
    bool     Fresh;
};

static ui_slot
UiFindSlot(ui_context* Ui, uint32_t Id, ui_key* Keys, uint32_t* Used, uint32_t Capacity)
{
    uint32_t Oldest = 0;
    for (uint32_t i = 0; i < *Used; ++i) {
        if (Keys[i].Id == Id) {
            Keys[i].LastFrame = Ui->FrameCount;
            return ui_slot{i, false};
        }

        if (Keys[i].LastFrame < Keys[Oldest].LastFrame)
            Oldest = i;
    }

    uint32_t Index = *Used < Capacity ? (*Used)++ : Oldest;
    Keys[Index] = ui_key{Id, Ui->FrameCount};
    return ui_slot{Index, true};
}

static ui_scroll*
UiFindScroll(ui_context* Ui, uint32_t Id)
{
    ui_slot Slot = UiFindSlot(Ui, Id, Ui->ScrollKeys, &Ui->ScrollsCount, COUNT(Ui->ScrollKeys));
    ui_scroll* State = Ui->Scrolls + Slot.Index;
    if (Slot.Fresh)
        *State = ui_scroll{};

    return State;
}

static ui_input_state*
UiFindInput(ui_context* Ui, uint32_t Id)
{
    ui_slot Slot = UiFindSlot(Ui, Id, Ui->InputKeys, &Ui->InputsCount, COUNT(Ui->InputKeys));
    ui_input_state* State = Ui->Inputs + Slot.Index;
    if (Slot.Fresh)
        *State = ui_input_state{};

    return State;
}

static ui_value_state*
UiFindValue(ui_context* Ui, uint32_t Id)
{
    ui_slot Slot = UiFindSlot(Ui, Id, Ui->ValueKeys, &Ui->ValuesCount, COUNT(Ui->ValueKeys));
    ui_value_state* State = Ui->Values + Slot.Index;
    if (Slot.Fresh)
        *State = ui_value_state{};

    State->Fresh = Slot.Fresh;

    return State;
}

static ui_popup_state*
UiFindPopup(ui_context* Ui, uint32_t Id)
{
    ui_slot Slot = UiFindSlot(Ui, Id, Ui->PopupKeys, &Ui->PopupsCount, COUNT(Ui->PopupKeys));
    ui_popup_state* State = Ui->Popups + Slot.Index;
    if (Slot.Fresh) {
        *State = ui_popup_state{};
        State->Size = float2{120.0f, 8.0f};
    }

    return State;
}

static ui_window_state*
UiFindWindow(ui_context* Ui, uint32_t Id)
{
    ui_slot Slot = UiFindSlot(Ui, Id, Ui->WindowKeys, &Ui->WindowsCount, COUNT(Ui->WindowKeys));
    ui_window_state* State = Ui->Windows + Slot.Index;
    if (Slot.Fresh) {
        *State = ui_window_state{};
        State->Open  = true;
        State->Size  = float2{260.0f, 180.0f};
        State->Order = ++Ui->NextOrder;
    }

    return State;
}

static ui_table_state*
UiFindTable(ui_context* Ui, uint32_t Id)
{
    ui_slot Slot = UiFindSlot(Ui, Id, Ui->TableKeys, &Ui->TablesCount, COUNT(Ui->TableKeys));
    ui_table_state* State = Ui->Tables + Slot.Index;
    if (Slot.Fresh)
        *State = ui_table_state{};

    return State;
}
