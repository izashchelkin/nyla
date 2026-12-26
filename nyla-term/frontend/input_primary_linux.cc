static void
OwnPrimary(frontend* App)
{
    viewport* Screen = &App->Screen;
    if (PointEqual(Screen->SelectionStart, Screen->SelectionEnd))
        return;

    uint8_t* Mark = App->Scratch.At;
    uint8_t* Text = PUSH_ALLOC_UNINITIALIZED(&App->Scratch, uint8_t, MAX_COPY_SIZE);
    uint32_t Size = 0;

    if (CopySelection(App, Text, &Size))
        WinSetClipboard(byteview{Text, Size}, WindowClipboard_Primary);
    else
        RequestSelection(App, true);

    App->Scratch.At = Mark;
}
