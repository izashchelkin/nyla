static void
EditorInitInput()
{
}

static void
EditorNativeKey(window_event* E)
{
    (void)E;
}

static uint32_t
EditorKeyCodepoint(window_event* E)
{
    NSString* Text = [(NSEvent*)E->Native charactersIgnoringModifiers];

    return [Text length] ? [Text characterAtIndex:0] : 0;
}

static int
EditorKeyText(window_event* E, char* Text, uint32_t Capacity)
{
    NSEvent* Native = (NSEvent*)E->Native;
    NSString* String = E->Modifiers & WindowModifier_Alt ? [Native charactersIgnoringModifiers] : [Native characters];
    if (![String getCString:Text maxLength:Capacity encoding:NSUTF8StringEncoding])
        return 0;

    return (int)strlen(Text);
}
