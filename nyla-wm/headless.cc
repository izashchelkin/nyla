static void
DisplayAddSignals(sigset_t* Signals)
{
}

static void
DisplayOpenMetrics()
{
    MetricsDisable(&App->Metrics.Handle);
}

static void
DisplayPublishSession()
{
}

static void
InputOpenDevices()
{
}

static void
DisplayPrepare()
{
}

static bool
DisplayRefreshWanted()
{
    return false;
}

static bool
DisplayRefreshScreen(screen_info* Screen)
{
    return false;
}

static bool
DisplayConnected()
{
    return true;
}

static bool
DisplayReady()
{
    return true;
}

static bool
DisplayPresent()
{
    return true;
}

static bool
DisplayFlipDone()
{
    return true;
}

static bool
DisplayFrameLost()
{
    return false;
}

static uint64_t
DisplayShownNs()
{
    return PresentClockNs();
}

static uint32_t
DisplayCreateFramebuffer(backbuffer_pool* Pool)
{
    return 0;
}

static void
DisplayFreeFramebuffer(backbuffer_pool* Pool)
{
}

static bool
DisplayScanout(backbuffer_pool* Pool)
{
    return false;
}

static void
DisplayRestoreTty()
{
}

static uint64_t
DisplayWakeAt()
{
    return 0;
}

static void
DisplayAcquire(uint64_t Now)
{
}

static void
DisplayWatch()
{
}

static void
DisplayDispatch()
{
}

static bool
CursorHeld()
{
    return false;
}

static void
CursorPlaneCheck()
{
    if (App->CursorX != (int32_t)App->Pointer.X || App->CursorY != (int32_t)App->Pointer.Y)
        App->RenderDirty = true;
}

static void
CursorPlaneUpdate()
{
}

static void
WmUpdateCursor()
{
}
