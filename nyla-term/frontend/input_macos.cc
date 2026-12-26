struct platform
{
    frontend* App;
    NSView*   Input;
    bool      ScrollMomentum;
};

static platform* Platform;

@interface InputView : NSView <NSTextInputClient> {
    NSMutableAttributedString* Marked;
}

@end

@implementation InputView

- (BOOL)acceptsFirstResponder
{
    return YES;
}

- (BOOL)hasMarkedText
{
    return [Marked length] != 0;
}

- (NSRange)markedRange
{
    return [self hasMarkedText] ? NSMakeRange(0, [Marked length]) : NSMakeRange(NSNotFound, 0);
}

- (NSRange)selectedRange
{
    return NSMakeRange(NSNotFound, 0);
}

- (NSArray*)validAttributesForMarkedText
{
    return @[];
}

- (void)unmarkText
{
    [Marked release];
    Marked = nil;
}

- (void)setMarkedText:(id)text selectedRange:(NSRange)selected replacementRange:(NSRange)replacement
{
    [self unmarkText];
    Marked = [text isKindOfClass:[NSAttributedString class]] ? [text mutableCopy]
                                                             : [[NSMutableAttributedString alloc] initWithString:text];
}

- (void)insertText:(id)text replacementRange:(NSRange)replacement
{
    [self unmarkText];

    NSString* String = [text isKindOfClass:[NSAttributedString class]] ? [text string] : text;
    NSData* Bytes = [String dataUsingEncoding:NSUTF8StringEncoding];
    if ([Bytes length] && [Bytes length] <= MAX_COPY_SIZE)
        Send(Platform->App, byteview{(uint8_t*)[Bytes bytes], (uint32_t)[Bytes length]}, true);
}

- (void)doCommandBySelector:(SEL)selector
{
}

- (NSAttributedString*)attributedSubstringForProposedRange:(NSRange)range actualRange:(NSRangePointer)actual
{
    if (actual)
        *actual = NSMakeRange(NSNotFound, 0);

    return nil;
}

- (NSUInteger)characterIndexForPoint:(NSPoint)point
{
    return NSNotFound;
}

- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actual
{
    frontend* App = Platform->App;
    NSRect Rect = NSMakeRect(ContentLeft(App) + App->Screen.CursorCol * App->Renderer.Font->CellWidth,
                             ContentTop(App) + (App->Screen.CursorRow + 1) * App->Renderer.Font->CellHeight,
                             App->Renderer.Font->CellWidth, App->Renderer.Font->CellHeight);

    Rect = [self convertRectFromBacking:Rect];
    Rect.origin.y = [self bounds].size.height - Rect.origin.y;

    if (actual)
        *actual = range;

    return [[self window] convertRectToScreen:[self convertRect:Rect toView:nil]];
}

- (void)dealloc
{
    [Marked release];
    [super dealloc];
}

@end

static void
MacKey(frontend* App, window_event* E)
{
    NSEvent* Native = (NSEvent*)E->Native;
    if (!Native) {
        Key(App, E->Key, E->Type == WindowEvent_KeyDown);
        return;
    }

    bool Shift = (E->Modifiers & WindowModifier_Shift) != 0;
    bool Ctrl = (E->Modifiers & (WindowModifier_Ctrl | WindowModifier_Super)) != 0;
    bool Alt = (E->Modifiers & WindowModifier_Alt) != 0;
    bool Command = (E->Modifiers & WindowModifier_Super) != 0;
    App->Input.Keys[Key_LeftShift] = Shift;
    App->Input.Keys[Key_LeftCtrl] = Ctrl;
    App->Input.Keys[Key_LeftAlt] = Alt;
    App->Input.Keys[Key_RightShift] = App->Input.Keys[Key_RightCtrl] = App->Input.Keys[Key_RightAlt] = false;

    if ([Native type] == NSEventTypeFlagsChanged) {
        FinishSelection(App);
        return;
    }

    if (E->Key == Key_Unknown) {
        NSString* Text = [Native charactersIgnoringModifiers];
        uint32_t Cp = [Text length] ? [Text characterAtIndex:0] : 0;
        if (Cp < 32)
            return;

        if (Cp >= 0xf700 && Cp <= 0xf8ff)
            return;
    }

    bool Down = E->Type == WindowEvent_KeyDown;
    App->Input.Keys[E->Key] = Down;

    if (Down)
        App->Input.Flags |= INPUT_FEEDBACK_PENDING;

    if (Down && Command && (E->Modifiers & WindowModifier_Ctrl) && E->Key == Key_F) {
        if (!E->Repeat)
            WinToggleFullscreen();

        return;
    }

    if (MetaKey(App, E->Key, Down))
        return;

    if (Down && Ctrl && Shift && E->Key == Key_C) {
        OwnClipboard(App);
        return;
    }

    if (Down && Ctrl && Shift && E->Key == Key_V) {
        Paste(App, WindowClipboard_Clipboard);
        return;
    }

    Key(App, E->Key, Down);

    if (!Down)
        return;

    if (!TextKey(E->Key))
        return;

    if (Ctrl) {
        NSString* Text = [Native charactersIgnoringModifiers];
        uint32_t Cp = [Text length] ? [Text characterAtIndex:0] : 0;
        if (Cp >= 'a' && Cp <= 'z')
            Cp -= 'a' - 'A';

        uint8_t Bytes[2] = {27, 0};

        if (Cp >= '@' && Cp <= '_')
            Bytes[1] = (uint8_t)(Cp & 31);
        else if (Cp == ' ' || Cp == '2')
            Bytes[1] = 0;
        else if (Cp == '?' || Cp == '8')
            Bytes[1] = 127;
        else
            return;

        Send(App, byteview{Bytes + (Alt ? 0 : 1), Alt ? 2u : 1u}, true);
    } else if (Alt) {
        NSData* Text = [[Native charactersIgnoringModifiers] dataUsingEncoding:NSUTF8StringEncoding];
        uint8_t Bytes[128] = {27};

        if ([Text length] && [Text length] < sizeof(Bytes)) {
            memcpy(Bytes + 1, [Text bytes], [Text length]);
            Send(App, byteview{Bytes, [Text length] + 1}, true);
        }
    } else {
        [Platform->Input interpretKeyEvents:@[ Native ]];
    }
}

static void
MacResetScroll()
{
    Platform->ScrollMomentum = false;
}

static bool
MacScrollAllowed(bool Precise, NSEventPhase Phase, NSEventPhase Momentum)
{
    if ((Phase | Momentum) & NSEventPhaseCancelled) {
        MacResetScroll();

        return false;
    }

    if (!Precise || (Phase & (NSEventPhaseMayBegin | NSEventPhaseBegan))) {
        MacResetScroll();
        Platform->ScrollMomentum = Precise;
    }

    if (Momentum != NSEventPhaseNone && !Platform->ScrollMomentum)
        return false;

    if (!Precise || (Momentum & NSEventPhaseEnded))
        MacResetScroll();

    return true;
}

static int32_t
MacScrollWheel(double Delta, bool Precise, NSEventPhase Phase, NSEventPhase Momentum, double LineHeight)
{
    if (!MacScrollAllowed(Precise, Phase, Momentum))
        return 0;

    if (!Precise)
        return (int32_t)Delta;

    DASSERT(LineHeight > 0);

    return (int32_t)(Delta > 0 ? ceil(Delta / LineHeight) : floor(Delta / LineHeight));
}

static void
PollEvents(frontend* App)
{
    if (!Platform)
        return;

    for (uint32_t i = 0; i < 1024; ++i) {
        window_event E{};

        if (!WinPollEvent(&E))
            break;

        NSEvent* Native = (NSEvent*)E.Native;
        if (Native && [Native window] != MacWindow->Window)
            continue;

        InvalidateEvent(App, &E);

        if (E.Type == WindowEvent_KeyDown || E.Type == WindowEvent_KeyUp ||
            (Native && [Native type] == NSEventTypeFlagsChanged)) {
            if (E.Type == WindowEvent_KeyDown)
                MacResetScroll();

            MacKey(App, &E);
        } else if (E.Type >= WindowEvent_MouseDown && E.Type <= WindowEvent_MouseWheel) {
            if (E.Type == WindowEvent_MouseDown)
                MacResetScroll();

            bool Precise = E.Type == WindowEvent_MouseWheel && Native && [Native hasPreciseScrollingDeltas];

            if (E.Type == WindowEvent_MouseWheel && Native) {
                bool Shift = App->Input.Keys[Key_LeftShift] || App->Input.Keys[Key_RightShift];
                bool Confirm = (App->Clipboard.Flags & CLIPBOARD_PASTE_CONFIRM) != 0;
                bool Reporting = !Confirm && !Shift && !App->Screen.Scroll && App->Screen.MouseMode != MouseMode_None &&
                                 (((App->Screen.Flags & VIEW_IN_ALT_SCREEN) != 0) || E.Mouse.x >= (int32_t)ContentLeft(App));

                if (Precise && !Reporting && !Confirm) {
                    double Scale = [Platform->Input convertSizeToBacking:NSMakeSize(0, 1)].height;
                    double Delta = [Native scrollingDeltaY] * Scale;
                    if (MacScrollAllowed(true, [Native phase], [Native momentumPhase]) && E.Mouse.y >= (int32_t)ContentTop(App))
                        ScrollPixels(App, Delta);

                    continue;
                }

                E.Mouse.Wheel = MacScrollWheel(
                    Reporting && Precise ? [Native deltaY] : [Native scrollingDeltaY], Precise, [Native phase], [Native momentumPhase],
                    [Platform->Input convertSizeFromBacking:NSMakeSize(0, App->Renderer.Font->CellHeight)].height);
                if (!E.Mouse.Wheel)
                    continue;
            }

            bool Reported = HandleMouse(App, &E, Precise ? 1 : 3);
            if (!Reported && E.Type == WindowEvent_MouseDown && E.Mouse.Button == MouseButton_Middle)
                Paste(App, WindowClipboard_Clipboard);
        } else if (E.Type == WindowEvent_Focus) {
            if (!E.Focused) {
                MacResetScroll();
                memset(App->Input.Keys, 0, sizeof(App->Input.Keys));
                App->Input.Flags &= ~INPUT_MOUSE_MASK;
                CancelPointer(App);
                [(InputView*)Platform->Input unmarkText];
            }

            if (App->Screen.Flags & VIEW_FOCUS_REPORTING)
                Send(App, E.Focused ? "\x1b[I"_s : "\x1b[O"_s, false);
        } else if (E.Type == WindowEvent_Resize) {
            if (App->Screen.Flags & VIEW_SELECTING)
                App->Screen.Flags &= ~(VIEW_SELECTED);

            CancelPointer(App);
            App->Input.Flags &= ~INPUT_MOUSE_MASK;
            RhiTriggerSwapchainRecreate();
        } else if (E.Type == WindowEvent_Quit) {
            App->Flags |= APP_QUIT;
            break;
        }
    }
}

@interface NylaWindowDelegate (Instances)
@end

@implementation NylaWindowDelegate (Instances)

- (void)newTerminalInstance:(id)sender
{
    NSWorkspaceOpenConfiguration* Config = [NSWorkspaceOpenConfiguration configuration];
    Config.createsNewApplicationInstance = YES;

    NSArray* Args = [[NSProcessInfo processInfo] arguments];
    Config.arguments = [Args subarrayWithRange:NSMakeRange(1, [Args count] - 1)];
    [[NSWorkspace sharedWorkspace] openApplicationAtURL:[[NSBundle mainBundle] bundleURL]
                                        configuration:Config
                                    completionHandler:nil];
}

- (NSMenu*)applicationDockMenu:(NSApplication*)sender
{
    NSMenu* Menu = [[[NSMenu alloc] initWithTitle:@""] autorelease];
    NSMenuItem* Item = [Menu addItemWithTitle:@"New Instance" action:@selector(newTerminalInstance:) keyEquivalent:@""];
    [Item setTarget:self];

    return Menu;
}

- (BOOL)applicationShouldHandleReopen:(NSApplication*)sender hasVisibleWindows:(BOOL)hasVisibleWindows
{
    return YES;
}

@end

@interface LiveResizeInputView : InputView {
    NSTimer* ResizeTimer;
}

- (void)stopResizeTimer;

@end

@implementation LiveResizeInputView

- (void)stopResizeTimer
{
    [ResizeTimer invalidate];
    [ResizeTimer release];
    ResizeTimer = nil;
}

- (void)viewWillStartLiveResize
{
    [super viewWillStartLiveResize];
    [self stopResizeTimer];

    frontend* App = Platform->App;
    App->Renderer.Flags |= RENDERER_LIVE_RESIZE;
    App->Renderer.Flags |= RENDERER_DIRTY;

    uint64_t Interval = App->Renderer.FrameInterval ? App->Renderer.FrameInterval : RhiGetTiming().RefreshNs / 1000;
    App->Renderer.FrameInterval = Interval;
    ResizeTimer = [[NSTimer alloc] initWithFireDate:[NSDate date]
                                         interval:Interval / 1000000.0
                                           target:self
                                         selector:@selector(resizeFrame:)
                                         userInfo:nil
                                          repeats:YES];

    [[NSRunLoop mainRunLoop] addTimer:ResizeTimer forMode:NSEventTrackingRunLoopMode];
}

- (void)setFrameSize:(NSSize)size
{
    [super setFrameSize:size];

    if (ResizeTimer) {
        uint64_t Now = GetMonoTimeMicros();
        uint64_t Next = Platform->App->Renderer.NextFrame;
        [ResizeTimer setFireDate:[NSDate dateWithTimeIntervalSinceNow:(Next > Now ? Next - Now : 0) / 1000000.0]];
    }
}

- (void)resizeFrame:(NSTimer*)timer
{
    @autoreleasepool {
        frontend* App = Platform->App;
        if (App->Flags & APP_QUIT)
            return;

        Read(App);

        uint64_t Now = GetMonoTimeMicros();
        uint32_t Width;
        uint32_t Height;
        WinGetSize(&Width, &Height);

        if (Width != App->Renderer.Width || Height != App->Renderer.Height) {
            if (App->Screen.Flags & VIEW_SELECTING)
                App->Screen.Flags &= ~(VIEW_SELECTED);

            App->Screen.Flags &= ~(VIEW_SELECTING | VIEW_SCROLLBAR_PRESSED | VIEW_SCROLLBAR_DRAGGING);
            App->Input.Flags &= ~INPUT_MOUSE_MASK;
            App->Renderer.Flags |= RENDERER_RESIZE_PENDING;
            App->Renderer.Flags |= RENDERER_REDRAW | RENDERER_URGENT;
        }

        if (FrameDeadline(App, Now) <= Now) {
            App->Renderer.NextFrame = Now + App->Renderer.FrameInterval;
            Frame(App, nullptr, !(App->Renderer.Flags & RENDERER_DIRTY), Now);
        }

        Now = GetMonoTimeMicros();

        uint64_t Next = Now + App->Renderer.FrameInterval;

        if (((App->Renderer.Flags & RENDERER_DIRTY) != 0) || ((App->Renderer.Flags & RENDERER_REDRAW) != 0) || ((App->Renderer.Flags & RENDERER_RESIZE_PENDING) != 0))
            Next = MaxU64(App->Renderer.NextFrame, Now + 1000);

        [timer setFireDate:[NSDate dateWithTimeIntervalSinceNow:(Next - Now) / 1000000.0]];
    }
}

- (void)viewDidEndLiveResize
{
    [self stopResizeTimer];

    frontend* App = Platform->App;
    App->Renderer.Flags &= ~(RENDERER_LIVE_RESIZE);
    App->Renderer.Flags |= RENDERER_RESIZE_PENDING;
    App->SessionState.Flags |= SESSION_SUBSCRIPTION_WANTED;
    App->Renderer.Flags |= RENDERER_DIRTY | RENDERER_URGENT;
    [super viewDidEndLiveResize];
}

- (void)dealloc
{
    [self stopResizeTimer];
    [super dealloc];
}

@end

static NSView*
CreateInputView(NSRect Frame)
{
    return [[LiveResizeInputView alloc] initWithFrame:Frame];
}

static void
PlatformInit(frontend* App)
{
    Frame(App, nullptr, false, 0);

    Platform = PUSH_ALLOC(&PermanentAlloc, platform, 1);
    Platform->App = App;

    NSView* Old = [MacWindow->Window contentView];
    NSView* Input = CreateInputView([Old frame]);
    [Input setWantsLayer:YES];
    [Input setLayer:MacWindow->Layer];
    [Input setLayerContentsPlacement:[Old layerContentsPlacement]];
    [MacWindow->Window setContentView:Input];
    [MacWindow->Window makeFirstResponder:Input];
    Platform->Input = Input;

    for (NSMenuItem* Parent in [[NSApp mainMenu] itemArray]) {
        for (NSMenuItem* Item in [[Parent submenu] itemArray])
            [Item setKeyEquivalent:@""];
    }
}
