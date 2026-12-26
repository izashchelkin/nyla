#define UI_TEXT_PANE_PAD 4.0f

static float
UiGutterWidth(ui_font* Font, uint32_t Lines)
{
    uint32_t Digits = 3;
    for (; Lines >= 1000; Lines /= 10)
        ++Digits;

    return Font->CellAdvance * (Digits + 1.5f);
}

static void
UiLineNumber(ui_context* Ui, float Right, float Y, uint32_t Line)
{
    char Number[16];
    int Width = snprintf(Number, sizeof(Number), "%u", Line + 1);
    UiText(Ui, Right - Ui->Font.CellAdvance * (Width + 0.5f), Y, 1.0f, Ui->Style.LineNumber, Number);
}
