struct macos_window
{
    NSAutoreleasePool* Pool;
    NSWindow*          Window;
    CAMetalLayer*      Layer;
    id                 Delegate;
    bool               Shown;
    bool               FullscreenRequested;
    bool               FullscreenRequestPending;
    bool               FullscreenTransition;
    bool               Quit;
    bool               Resize;
    bool               Repaint;
    bool               Focused;
    bool               Occluded;
    bool               OccludedReported;
    bool               ReleaseKeys;
    bool               WakePending;
    bool               KeysDown[KEY_COUNT];
    double             WheelRemainder;
};

static macos_window* MacWindow;

static NSWindow*
WinGetNativeWindow()
{
    return MacWindow->Window;
}

static void
WinSetTitle(byteview Title)
{
    DASSERT(WinOpened);

    NSString* Text = [[NSString alloc] initWithBytes:Title.Data length:Title.Size encoding:NSUTF8StringEncoding];
    if (Text)
        [MacWindow->Window setTitle:Text];

    [Text release];
}

static uint32_t
MacReadModifiers(NSEventModifierFlags Flags)
{
    return ((Flags & NSEventModifierFlagShift) ? WindowModifier_Shift : 0u) |
           ((Flags & NSEventModifierFlagControl) ? WindowModifier_Ctrl : 0u) |
           ((Flags & NSEventModifierFlagOption) ? WindowModifier_Alt : 0u) |
           ((Flags & NSEventModifierFlagCommand) ? WindowModifier_Super : 0u) |
           ((Flags & NSEventModifierFlagCapsLock) ? WindowModifier_CapsLock : 0u);
}

static void
MacWake()
{
    if (MacWindow->WakePending)
        return;

    MacWindow->WakePending = true;

    NSEvent* Event = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                        location:NSZeroPoint
                                   modifierFlags:0
                                       timestamp:0
                                    windowNumber:0
                                         context:nil
                                         subtype:0
                                           data1:0
                                           data2:0];
    [NSApp postEvent:Event atStart:NO];
}

static void
MacWaitSourceReady(CFFileDescriptorRef Descriptor, CFOptionFlags Flags, void* Userdata)
{
    MacWake();
}

static void
MacApplyFullscreen()
{
    if (!MacWindow->Shown)
        return;

    if (MacWindow->Quit)
        return;

    if (MacWindow->FullscreenTransition)
        return;

    if (!MacWindow->FullscreenRequestPending)
        return;

    MacWindow->FullscreenRequestPending = false;

    bool Fullscreen = ([MacWindow->Window styleMask] & NSWindowStyleMaskFullScreen) != 0;
    if (Fullscreen == MacWindow->FullscreenRequested)
        return;

    MacWindow->FullscreenTransition = true;
    [MacWindow->Window toggleFullScreen:nil];
}

static void
WinSetFullscreen(bool Fullscreen)
{
    DASSERT(WinOpened);

    MacWindow->FullscreenRequested = Fullscreen;
    MacWindow->FullscreenRequestPending = true;
    MacApplyFullscreen();
}

static void
WinToggleFullscreen()
{
    WinSetFullscreen(!MacWindow->FullscreenRequested);
}

static void
WinSetMaxSize(uint32_t Width, uint32_t Height)
{
    DASSERT(WinOpened);

    WinConfig.Width = Width;
    WinConfig.Height = Height;
    WinConfig.MaxSize = true;
    WinApplyDeviceProfile();

    NSSize Size = NSMakeSize(WinConfig.Width, WinConfig.Height);
    [MacWindow->Window setContentMaxSize:Size];
    if (!([MacWindow->Window styleMask] & NSWindowStyleMaskFullScreen))
        [MacWindow->Window setContentSize:Size];
}

@interface NylaWindowDelegate : NSObject <NSWindowDelegate, NSApplicationDelegate>
@end

@implementation NylaWindowDelegate

- (void)toggleFullscreen:(id)sender
{
    WinToggleFullscreen();
}

- (BOOL)windowShouldClose:(NSWindow*)sender
{
    MacWindow->Quit = true;
    MacWake();

    return NO;
}

- (void)windowDidResize:(NSNotification*)notification
{
    MacWindow->Resize = true;
    MacWake();
}

- (void)windowDidChangeBackingProperties:(NSNotification*)notification
{
    MacWindow->Resize = true;
    MacWake();
}

- (void)windowWillEnterFullScreen:(NSNotification*)notification
{
    if (!MacWindow->FullscreenRequestPending)
        MacWindow->FullscreenRequested = true;

    MacWindow->FullscreenTransition = true;
}

- (void)windowDidEnterFullScreen:(NSNotification*)notification
{
    MacWindow->FullscreenTransition = false;
    MacWindow->Resize = true;
    MacWake();
    MacApplyFullscreen();
}

- (void)windowWillExitFullScreen:(NSNotification*)notification
{
    if (!MacWindow->FullscreenRequestPending)
        MacWindow->FullscreenRequested = false;

    MacWindow->FullscreenTransition = true;
}

- (void)windowDidExitFullScreen:(NSNotification*)notification
{
    MacWindow->FullscreenTransition = false;
    MacWindow->Resize = true;
    MacWake();
    MacApplyFullscreen();
}

- (void)windowDidFailToEnterFullScreen:(NSWindow*)window
{
    MacWindow->FullscreenTransition = false;
    MacWindow->FullscreenRequested = false;
    MacWindow->FullscreenRequestPending = false;
}

- (void)windowDidFailToExitFullScreen:(NSWindow*)window
{
    MacWindow->FullscreenTransition = false;
    MacWindow->FullscreenRequested = true;
    MacWindow->FullscreenRequestPending = false;
}

- (void)windowDidBecomeKey:(NSNotification*)notification
{
    MacWake();
}

- (void)windowDidResignKey:(NSNotification*)notification
{
    MacWake();
}

- (void)windowDidChangeOcclusionState:(NSNotification*)notification
{
    MacWindow->Occluded = !([MacWindow->Window occlusionState] & NSWindowOcclusionStateVisible);
    MacWake();
}

- (void)windowDidExpose:(NSNotification*)notification
{
    MacWindow->Repaint = true;
    MacWake();
}

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)sender
{
    MacWindow->Quit = true;
    MacWake();

    return NSTerminateCancel;
}

@end

static key
MacConvertKey(uint16_t code)
{
    switch (code) {
#define MAC_KEY(name, value) \
    case kVK_##name: {       \
        return Key_##value;  \
    } break;
        MAC_KEY(Escape, Escape)

        MAC_KEY(ANSI_Grave, Grave)

        MAC_KEY(ANSI_1, 1)

        MAC_KEY(ANSI_2, 2)

        MAC_KEY(ANSI_3, 3)

        MAC_KEY(ANSI_4, 4)

        MAC_KEY(ANSI_5, 5)

        MAC_KEY(ANSI_6, 6)

        MAC_KEY(ANSI_7, 7)

        MAC_KEY(ANSI_8, 8)

        MAC_KEY(ANSI_9, 9)

        MAC_KEY(ANSI_0, 0)

        MAC_KEY(ANSI_Minus, Minus)

        MAC_KEY(ANSI_Equal, Equal)

        MAC_KEY(Delete, Backspace)

        MAC_KEY(Tab, Tab)

        MAC_KEY(ANSI_Q, Q)

        MAC_KEY(ANSI_W, W)

        MAC_KEY(ANSI_E, E)

        MAC_KEY(ANSI_R, R)

        MAC_KEY(ANSI_T, T)

        MAC_KEY(ANSI_Y, Y)

        MAC_KEY(ANSI_U, U)

        MAC_KEY(ANSI_I, I)

        MAC_KEY(ANSI_O, O)

        MAC_KEY(ANSI_P, P)

        MAC_KEY(ANSI_LeftBracket, LeftBracket)

        MAC_KEY(ANSI_RightBracket, RightBracket)

        MAC_KEY(Return, Enter)

        MAC_KEY(ANSI_KeypadEnter, Enter)

        MAC_KEY(CapsLock, CapsLock)

        MAC_KEY(ANSI_A, A)

        MAC_KEY(ANSI_S, S)

        MAC_KEY(ANSI_D, D)

        MAC_KEY(ANSI_F, F)

        MAC_KEY(ANSI_G, G)

        MAC_KEY(ANSI_H, H)

        MAC_KEY(ANSI_J, J)

        MAC_KEY(ANSI_K, K)

        MAC_KEY(ANSI_L, L)

        MAC_KEY(ANSI_Semicolon, Semicolon)

        MAC_KEY(ANSI_Quote, Apostrophe)

        MAC_KEY(Shift, LeftShift)

        MAC_KEY(ANSI_Z, Z)

        MAC_KEY(ANSI_X, X)

        MAC_KEY(ANSI_C, C)

        MAC_KEY(ANSI_V, V)

        MAC_KEY(ANSI_B, B)

        MAC_KEY(ANSI_N, N)

        MAC_KEY(ANSI_M, M)

        MAC_KEY(ANSI_Comma, Comma)

        MAC_KEY(ANSI_Period, Period)

        MAC_KEY(ANSI_Slash, Slash)

        MAC_KEY(RightShift, RightShift)

        MAC_KEY(Control, LeftCtrl)

        MAC_KEY(Option, LeftAlt)

        MAC_KEY(Space, Space)

        MAC_KEY(RightOption, RightAlt)

        MAC_KEY(RightControl, RightCtrl)

        MAC_KEY(LeftArrow, ArrowLeft)

        MAC_KEY(RightArrow, ArrowRight)

        MAC_KEY(UpArrow, ArrowUp)

        MAC_KEY(DownArrow, ArrowDown)

        MAC_KEY(Home, Home)

        MAC_KEY(End, End)

        MAC_KEY(PageUp, PageUp)

        MAC_KEY(PageDown, PageDown)

        MAC_KEY(Help, Insert)

        MAC_KEY(ForwardDelete, Delete)

        MAC_KEY(F1, F1)

        MAC_KEY(F2, F2)

        MAC_KEY(F3, F3)

        MAC_KEY(F4, F4)

        MAC_KEY(F5, F5)

        MAC_KEY(F6, F6)

        MAC_KEY(F7, F7)

        MAC_KEY(F8, F8)

        MAC_KEY(F9, F9)

        MAC_KEY(F10, F10)

        MAC_KEY(F11, F11)

        MAC_KEY(F12, F12)
#undef MAC_KEY

    default: {
        return Key_Unknown;
    } break;
    }
}

static void
Init1()
{
    MacWindow = PUSH_ALLOC(&PermanentAlloc, macos_window, 1);
    MacWindow->Pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    MacWindow->Delegate = [[NylaWindowDelegate alloc] init];
    [NSApp setDelegate:MacWindow->Delegate];
    [NSApp finishLaunching];
}

static void
MacSetMenus(NSString* Title)
{
    NSMenu* Menu = [[[NSMenu alloc] initWithTitle:@""] autorelease];
    NSMenuItem* AppItem = [Menu addItemWithTitle:Title action:nullptr keyEquivalent:@""];
    NSMenu* AppMenu = [[[NSMenu alloc] initWithTitle:Title] autorelease];
    [AppItem setSubmenu:AppMenu];

    NSMenuItem* Quit = [AppMenu addItemWithTitle:[@"Quit " stringByAppendingString:Title]
                                          action:@selector(terminate:)
                                   keyEquivalent:@"q"];

    [Quit setTarget:NSApp];

    NSMenuItem* ViewItem = [Menu addItemWithTitle:@"View" action:nullptr keyEquivalent:@""];
    NSMenu* ViewMenu = [[[NSMenu alloc] initWithTitle:@"View"] autorelease];
    [ViewItem setSubmenu:ViewMenu];

    NSMenuItem* Fullscreen =
        [ViewMenu addItemWithTitle:@"Enter Full Screen" action:@selector(toggleFullscreen:) keyEquivalent:@"f"];

    [Fullscreen setKeyEquivalentModifierMask:NSEventModifierFlagCommand | NSEventModifierFlagControl];
    [Fullscreen setTarget:MacWindow->Delegate];

    NSMenuItem* WindowItem = [Menu addItemWithTitle:@"Window" action:nullptr keyEquivalent:@""];
    NSMenu* WindowMenu = [[[NSMenu alloc] initWithTitle:@"Window"] autorelease];
    [WindowItem setSubmenu:WindowMenu];

    NSMenuItem* Close = [WindowMenu addItemWithTitle:@"Close" action:@selector(performClose:) keyEquivalent:@"w"];
    [Close setTarget:MacWindow->Window];

    NSMenuItem* Minimize =
        [WindowMenu addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];

    [Minimize setTarget:MacWindow->Window];

    NSMenuItem* Zoom = [WindowMenu addItemWithTitle:@"Zoom" action:@selector(performZoom:) keyEquivalent:@""];
    [Zoom setTarget:MacWindow->Window];
    [NSApp setMainMenu:Menu];
    [NSApp setWindowsMenu:WindowMenu];
}

static void
WinGetSize(uint32_t* width, uint32_t* height)
{
    NSView* view = [MacWindow->Window contentView];
    NSRect bounds = [view convertRectToBacking:[view bounds]];
    *width = (uint32_t)bounds.size.width;
    *height = (uint32_t)bounds.size.height;
    MacWindow->Layer.contentsScale = [MacWindow->Window backingScaleFactor];
    MacWindow->Layer.drawableSize = bounds.size;
}

static void
WinOpen()
{
    DASSERT(!WinOpened);
    WinApplyDeviceProfile();

    NSString* Title = [NSString stringWithUTF8String:WinConfig.Title];
    DASSERT(Title, "invalid window title");

    MacWindow->Window =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, WinConfig.Width, WinConfig.Height)
                                    styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                              NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                                      backing:NSBackingStoreBuffered
                                        defer:NO];

    [MacWindow->Window setReleasedWhenClosed:NO];
    [MacWindow->Window setTitle:Title];
    [MacWindow->Window setDelegate:MacWindow->Delegate];
    [MacWindow->Window setCollectionBehavior:NSWindowCollectionBehaviorFullScreenPrimary];
    [MacWindow->Window setAcceptsMouseMovedEvents:YES];

    if (WinConfig.MaxSize)
        [MacWindow->Window setContentMaxSize:NSMakeSize(WinConfig.Width, WinConfig.Height)];

    [MacWindow->Window center];
    MacSetMenus(Title);

    NSView* view = [MacWindow->Window contentView];
    [view setWantsLayer:YES];
    MacWindow->Layer = [CAMetalLayer layer];
    [view setLayer:MacWindow->Layer];
    [view setLayerContentsPlacement:NSViewLayerContentsPlacementTopLeft];
    WinOpened = true;
    WinSetFullscreen(WinConfig.Fullscreen);

    uint32_t width, height;
    WinGetSize(&width, &height);
}

static void
WinShow()
{
    [MacWindow->Window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    MacWindow->Shown = true;
    MacApplyFullscreen();
}

static uint64_t
WinGetFrameIntervalUs()
{
    NSScreen* screen = [MacWindow->Window screen];
    CGDirectDisplayID display = (CGDirectDisplayID)[[screen deviceDescription][@"NSScreenNumber"] unsignedIntValue];
    CGDisplayModeRef mode = CGDisplayCopyDisplayMode(display);
    double rate = mode ? CGDisplayModeGetRefreshRate(mode) : 0;

    if (mode)
        CGDisplayModeRelease(mode);

    return (uint64_t)(1'000'000.0 / (rate > 0 ? rate : 60.0));
}

static float
WinGetPixelScale()
{
    return (float)[MacWindow->Window backingScaleFactor];
}

static uint32_t
WinGetContentScale()
{
    return [NSScreen mainScreen].backingScaleFactor > 1.5 ? 200 : 100;
}

static uint32_t
WinGetSubpixelOrder()
{
    return 0;
}

static void
MacReadKey(NSEvent* Event, window_event* OutEvent)
{
    *OutEvent = window_event{};
    OutEvent->Modifiers = MacReadModifiers([Event modifierFlags]);
    OutEvent->Repeat = [Event type] == NSEventTypeKeyDown && [Event isARepeat];

    key Code = MacConvertKey([Event keyCode]);
    bool Down = [Event type] == NSEventTypeKeyDown;

    if ([Event type] == NSEventTypeFlagsChanged) {
        NSEventModifierFlags Mask;

        switch (Code) {
        case Key_LeftShift: {
            Mask = NX_DEVICELSHIFTKEYMASK;
        } break;

        case Key_RightShift: {
            Mask = NX_DEVICERSHIFTKEYMASK;
        } break;

        case Key_LeftCtrl: {
            Mask = NX_DEVICELCTLKEYMASK;
        } break;

        case Key_RightCtrl: {
            Mask = NX_DEVICERCTLKEYMASK;
        } break;

        case Key_LeftAlt: {
            Mask = NX_DEVICELALTKEYMASK;
        } break;

        case Key_RightAlt: {
            Mask = NX_DEVICERALTKEYMASK;
        } break;

        case Key_CapsLock: {
            Mask = NSEventModifierFlagCapsLock;
        } break;

        default: {
            OutEvent->Type = WindowEvent_Native;

            return;
        } break;
        }

        Down = ([Event modifierFlags] & Mask) != 0;
    }

    MacWindow->KeysDown[Code] = Down;
    OutEvent->Type = Down ? WindowEvent_KeyDown : WindowEvent_KeyUp;
    OutEvent->Key = Code;
}

static int32_t
MacScrollWheel(double Delta, bool Precise)
{
    double PointsPerStep = 40.0;
    MacWindow->WheelRemainder += Precise ? Delta : Delta * PointsPerStep;

    int32_t Steps = (int32_t)(MacWindow->WheelRemainder / PointsPerStep);
    MacWindow->WheelRemainder -= Steps * PointsPerStep;

    return Steps;
}

static bool
WinPollEvent(window_event* OutEvent)
{
    *OutEvent = window_event{};
    [MacWindow->Pool drain];
    MacWindow->Pool = [[NSAutoreleasePool alloc] init];

    if (MacWindow->Quit) {
        OutEvent->Type = WindowEvent_Quit;

        return true;
    }

    if (MacWindow->Resize) {
        MacWindow->Resize = false;
        OutEvent->Type = WindowEvent_Resize;

        return true;
    }

    if (MacWindow->Repaint) {
        MacWindow->Repaint = false;
        OutEvent->Type = WindowEvent_Repaint;

        return true;
    }

    if (MacWindow->Shown && MacWindow->Occluded != MacWindow->OccludedReported) {
        MacWindow->OccludedReported = MacWindow->Occluded;
        OutEvent->Type = WindowEvent_Visibility;
        OutEvent->Visible = !MacWindow->Occluded;

        return true;
    }

    bool Focused = [MacWindow->Window isKeyWindow];
    if (Focused != MacWindow->Focused) {
        MacWindow->Focused = Focused;

        if (!Focused) {
            MacWindow->WheelRemainder = 0;
            MacWindow->ReleaseKeys = true;
        }

        OutEvent->Type = WindowEvent_Focus;
        OutEvent->Focused = Focused;

        return true;
    }

    if (MacWindow->ReleaseKeys) {
        for (uint32_t i = 1; i < KEY_COUNT; ++i) {
            if (!MacWindow->KeysDown[i])
                continue;

            MacWindow->KeysDown[i] = false;
            OutEvent->Type = WindowEvent_KeyUp;
            OutEvent->Key = (key)i;

            return true;
        }

        MacWindow->ReleaseKeys = false;
    }

    NSEvent* Native = [NSApp nextEventMatchingMask:NSEventMaskAny
                                         untilDate:[NSDate distantPast]
                                            inMode:NSDefaultRunLoopMode
                                           dequeue:YES];
    if (!Native)
        return false;

    if ([Native type] == NSEventTypeApplicationDefined)
        MacWindow->WakePending = false;

    OutEvent->Type = WindowEvent_Native;
    OutEvent->Modifiers = MacReadModifiers([Native modifierFlags]);

    NSEventType Type = [Native type];

    if ([Native window] != MacWindow->Window) {
        [NSApp sendEvent:Native];
    } else if (Type == NSEventTypeKeyDown || Type == NSEventTypeKeyUp || Type == NSEventTypeFlagsChanged) {
        MacReadKey(Native, OutEvent);

        if (Type == NSEventTypeKeyDown && ([Native modifierFlags] & NSEventModifierFlagCommand) && ![Native isARepeat])
            [[NSApp mainMenu] performKeyEquivalent:Native];
    } else {
        NSView* View = [MacWindow->Window contentView];
        NSPoint Point = [View convertPoint:[Native locationInWindow] fromView:nil];
        Point.y = [View bounds].size.height - Point.y;
        Point = [View convertPointToBacking:Point];
        OutEvent->Mouse.x = (int32_t)Point.x;
        OutEvent->Mouse.y = (int32_t)Point.y;

        switch (Type) {
        case NSEventTypeLeftMouseDown:
        case NSEventTypeRightMouseDown:
        case NSEventTypeOtherMouseDown:
        case NSEventTypeLeftMouseUp:
        case NSEventTypeRightMouseUp:
        case NSEventTypeOtherMouseUp: {
            OutEvent->Type = Type == NSEventTypeLeftMouseDown || Type == NSEventTypeRightMouseDown ||
                                     Type == NSEventTypeOtherMouseDown
                                 ? WindowEvent_MouseDown
                                 : WindowEvent_MouseUp;

            OutEvent->Mouse.Button = [Native buttonNumber] == 0   ? MouseButton_Left
                                     : [Native buttonNumber] == 1 ? MouseButton_Right
                                                                  : MouseButton_Middle;

            [NSApp sendEvent:Native];
        } break;

        case NSEventTypeMouseMoved:
        case NSEventTypeLeftMouseDragged:
        case NSEventTypeRightMouseDragged:
        case NSEventTypeOtherMouseDragged: {
            OutEvent->Type = WindowEvent_MouseMove;
        } break;

        case NSEventTypeScrollWheel: {
            OutEvent->Type = WindowEvent_MouseWheel;
            OutEvent->Mouse.Wheel = MacScrollWheel([Native scrollingDeltaY], [Native hasPreciseScrollingDeltas]);
        } break;

        default: {
            [NSApp sendEvent:Native];
        } break;
        }
    }

    OutEvent->Native = Native;

    return true;
}


static void
WinWaitSource(uint64_t Now, uint64_t Deadline, window_wait_source* Source)
{
    pollfd Fd{Source ? (int)Source->Handle : -1,
              (short)(Source ? (Source->Read ? POLLIN : 0) | (Source->Write ? POLLOUT : 0) : 0), 0};

    if (MacWindow->Quit)
        return;

    if (MacWindow->Resize)
        return;

    if (MacWindow->Repaint)
        return;

    if (MacWindow->ReleaseKeys)
        return;

    if ([MacWindow->Window isKeyWindow] != MacWindow->Focused)
        return;

    if (poll(&Fd, 1, 0) > 0)
        return;

    if (Deadline <= Now)
        return;

    CFFileDescriptorRef Descriptor = nullptr;
    CFRunLoopSourceRef RunLoopSource = nullptr;

    if (Source) {
        Descriptor = CFFileDescriptorCreate(kCFAllocatorDefault, Fd.fd, false, MacWaitSourceReady, nullptr);
        CFFileDescriptorEnableCallBacks(Descriptor, (Source->Read ? kCFFileDescriptorReadCallBack : 0) |
                                                        (Source->Write ? kCFFileDescriptorWriteCallBack : 0));
        RunLoopSource = CFFileDescriptorCreateRunLoopSource(kCFAllocatorDefault, Descriptor, 0);
        CFRunLoopAddSource(CFRunLoopGetMain(), RunLoopSource, kCFRunLoopDefaultMode);
    }

    NSDate* Until = Deadline == UINT64_MAX ? [NSDate distantFuture]
                                           : [NSDate dateWithTimeIntervalSinceNow:(Deadline - Now) / 1000000.0];
    [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:Until inMode:NSDefaultRunLoopMode dequeue:NO];

    if (Source) {
        CFRunLoopRemoveSource(CFRunLoopGetMain(), RunLoopSource, kCFRunLoopDefaultMode);
        CFFileDescriptorInvalidate(Descriptor);
        CFRelease(RunLoopSource);
        CFRelease(Descriptor);
    }
}
