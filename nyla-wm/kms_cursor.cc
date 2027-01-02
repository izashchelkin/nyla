static bool
CursorHeld()
{
    return App->CursorScheduled && App->Kms.FlipPending;
}

static bool
CaptureWantsCursor()
{
    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        capture_session* Session = &App->CaptureSessions[i];
        if (Session->Connection && Session->Cursor)
            return true;
    }

    return false;
}

static void
CursorPlanePrepare()
{
    surface_window* Window = App->Pointer.CursorWindow ? WindowFromHandle(App->Pointer.CursorWindow) : nullptr;
    surface_window* View = Window && Window->Mapped ? Window : nullptr;
    uint8_t* Pixels = View ? WindowPixels(View) : nullptr;
    View = Pixels ? View : nullptr;
    cursor_picture* Picture = &CursorPictures[App->Pointer.CursorPicture];

    cursor_plane_image Key{};
    Key.Window = View ? App->Pointer.CursorWindow : 0;
    Key.Content = View ? View->Content : App->Pointer.CursorPicture;
    Key.HotspotX = View ? App->Pointer.HotspotX : Picture->HotspotX;
    Key.HotspotY = View ? App->Pointer.HotspotY : Picture->HotspotY;
    Key.Scale = View ? (uint32_t)MAX(View->Scale, 1) : 1;
    Key.Screen = ScreenScale(&App->Screen);
    Key.Hidden = App->Pointer.CursorHidden;
    if (App->CursorPlaneKnown && !memcmp(&Key, &App->CursorPlaneImage, sizeof(Key)))
        return;

    App->CursorPlaneKnown = true;
    App->CursorPlaneImage = Key;
    App->CursorPlaneSet = false;
    App->CursorPlaneFits = true;
    if (Key.Hidden)
        return;

    uint32_t SourceWidth = View ? MIN(View->Width, (uint32_t)CURSOR_SIZE) : CursorPictureWidth(Picture);
    uint32_t SourceHeight = View ? MIN(View->Height, (uint32_t)CURSOR_SIZE) : CursorPictureHeight(Picture);
    uint32_t Divisor = 120 * Key.Scale;
    uint32_t Width = MAX((SourceWidth * Key.Screen + Divisor / 2) / Divisor, 1u);
    uint32_t Height = MAX((SourceHeight * Key.Screen + Divisor / 2) / Divisor, 1u);
    App->CursorPlaneFits = Width <= App->Kms.CursorWidth && Height <= App->Kms.CursorHeight;
    if (!App->CursorPlaneFits)
        return;

    uint32_t Buffer = (App->Kms.CursorShown + 1) % KMS_CURSOR_BUFFERS;
    for (uint32_t Y = 0; Y < App->Kms.CursorHeight; ++Y) {
        uint32_t* Out = App->Kms.CursorPixels[Buffer] + (uint64_t)Y * App->Kms.CursorWidth;
        uint32_t SourceY = (2 * Y + 1) * SourceHeight / (2 * Height);

        for (uint32_t X = 0; X < App->Kms.CursorWidth; ++X) {
            uint32_t SourceX = (2 * X + 1) * SourceWidth / (2 * Width);
            uint32_t Pixel = 0;
            if (X < Width && Y < Height && View) {
                Pixel = ((uint32_t*)(Pixels + (uint64_t)SourceY * View->Stride))[SourceX];
                Pixel = View->Opaque ? Pixel | 0xFF000000u : Pixel >> 24 ? Pixel : 0;
            } else if (X < Width && Y < Height) {
                Pixel = CursorPicturePixel(Picture, SourceX, SourceY);
            }

            Out[X] = Pixel;
        }
    }

    App->CursorPlaneBuffer = Buffer;
    App->CursorPlaneHotspotX = CLAMP(Key.HotspotX * (int32_t)Key.Screen / 120, 0, (int32_t)Width - 1);
    App->CursorPlaneHotspotY = CLAMP(Key.HotspotY * (int32_t)Key.Screen / 120, 0, (int32_t)Height - 1);
}

static void
CursorPlaneCheck()
{
    bool Usable = App->Kms.CursorWidth && !App->Kms.CursorFailed && App->Kms.Active && App->Kms.Connected;
    bool Plane = Usable && !CaptureWantsCursor();
    if (Plane) {
        if (App->Stage != FrameStage_Upload && App->Stage != FrameStage_Capture)
            CursorPlanePrepare();

        Plane = App->CursorPlaneFits;
    }

    if (!Plane && Usable && !App->Kms.Modeset && (App->CursorOnPlane || App->Kms.CursorStale)) {
        App->Kms.CursorStale = true;
        if (!App->Kms.FlipPending && KmsCursor(DRM_MODE_CURSOR_BO, 0, 0, 0, 0, 0))
            App->Kms.CursorStale = false;
    }

    if (Plane != App->CursorOnPlane) {
        App->CursorOnPlane = Plane;
        App->CursorPlaneSet = false;
        App->RenderDirty = true;
    }

    bool Moved = App->CursorX != (int32_t)App->Pointer.X || App->CursorY != (int32_t)App->Pointer.Y;
    if (!Plane) {
        App->CursorScheduled = false;
        App->RenderDirty = App->RenderDirty || Moved;
        return;
    }

    if (App->CursorScheduled || (!Moved && App->CursorPlaneSet && !App->Kms.CursorStale))
        return;

    App->CursorScheduled = true;
    if (!App->Kms.FlipPending && PresentClockNs() >= App->Kms.VblankNs + KMS_VBLANK_FRESH_NS)
        KmsReadVblank();

    App->CursorAt = KmsCursorDueNs(PresentClockNs());
}

static void
CursorPlaneUpdate()
{
    App->CursorScheduled = false;
    if (!App->CursorOnPlane || !App->Kms.Active || App->Kms.Modeset || App->Kms.CursorFailed)
        return;

    CursorTakePosition();
    cursor_plane_image* Image = &App->CursorPlaneImage;
    bool Set = App->CursorPlaneSet && !App->Kms.CursorStale;
    if (Image->Hidden) {
        if (!Set && KmsCursor(DRM_MODE_CURSOR_BO, 0, 0, 0, 0, 0)) {
            App->CursorPlaneSet = true;
            App->Kms.CursorStale = false;
        }

        return;
    }

    int32_t X = (App->CursorX - Image->HotspotX) * (int32_t)Image->Screen / 120;
    int32_t Y = (App->CursorY - Image->HotspotY) * (int32_t)Image->Screen / 120;
    uint32_t Flags = Set ? DRM_MODE_CURSOR_MOVE : DRM_MODE_CURSOR_BO | DRM_MODE_CURSOR_MOVE;
    uint32_t Buffer = App->CursorPlaneBuffer;
    if (!KmsCursor(Flags, App->Kms.CursorHandles[Buffer], X, Y, App->CursorPlaneHotspotX, App->CursorPlaneHotspotY))
        return;

    App->Kms.CursorShown = Buffer;
    App->Kms.CursorStale = false;
    App->CursorPlaneSet = true;
}

static void
WmUpdateCursor()
{
    if (!App->CursorScheduled || CursorHeld() || App->CursorAt > PresentClockNs())
        return;

    uint64_t DueNs = App->CursorAt;
    InputDispatch();
    CursorPlaneUpdate();
    uint64_t Cost = MIN(PresentClockNs() - DueNs, KmsRefreshNs() / 4);
    App->CursorCostNs = MAX(Cost, App->CursorCostNs - App->CursorCostNs / 32);
}
