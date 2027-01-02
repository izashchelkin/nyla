static bool
SyncPointSignaled(sync_point* Sync)
{
    uint64_t Point = 0;
    drm_syncobj_timeline_array Query{};
    Query.handles       = (uint64_t)&Sync->Timeline->Handle;
    Query.points        = (uint64_t)&Point;
    Query.count_handles = 1;

    return ioctl(App->SyncDrmFd, DRM_IOCTL_SYNCOBJ_QUERY, &Query) == 0 && Point >= Sync->Point;
}

static int
SyncPointEventfd(sync_point* Sync)
{
    int Fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (Fd < 0)
        return -1;

    drm_syncobj_eventfd Wait{};
    Wait.handle = Sync->Timeline->Handle;
    Wait.point  = Sync->Point;
    Wait.fd     = Fd;
    if (ioctl(App->SyncDrmFd, DRM_IOCTL_SYNCOBJ_EVENTFD, &Wait) < 0) {
        close(Fd);
        return -1;
    }

    return Fd;
}

static void
SyncInit(dev_t Device)
{
    if (App->SyncDrmFd >= 0)
        return;

    char Path[64];
    snprintf(Path, sizeof(Path), "/sys/dev/char/%u:%u/device/drm", major(Device), minor(Device));
    DIR* Dir = opendir(Path);
    if (!Dir)
        return;

    int Fd = -1;
    for (dirent* Entry; Fd < 0 && (Entry = readdir(Dir));) {
        if (strncmp(Entry->d_name, "renderD", 7))
            continue;

        char Node[64];
        snprintf(Node, sizeof(Node), "/dev/dri/%s", Entry->d_name);
        Fd = open(Node, O_RDWR | O_CLOEXEC);
    }

    closedir(Dir);
    if (Fd < 0)
        return;

    drm_get_cap Cap{};
    Cap.capability = DRM_CAP_SYNCOBJ_TIMELINE;
    if (ioctl(Fd, DRM_IOCTL_GET_CAP, &Cap) < 0 || !Cap.value) {
        close(Fd);
        return;
    }

    App->SyncDrmFd = Fd;
    WaylandEnableGlobal(Object_SyncManager);
}

static bool
SyncCommitReady(connection* Connection, uint32_t ObjectId)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    if (!Window->SyncId)
        return true;

    sync_point* Acquire = &Window->PendingAcquire;
    sync_point* Release = &Window->PendingRelease;
    backbuffer* Backbuffer = Window->PendingAttach ? Window->PendingBackbuffer : nullptr;
    if (!Backbuffer) {
        if (Acquire->Timeline || Release->Timeline)
            WaylandError(Connection, Window->SyncId, SYNC_SURFACE_ERROR_NO_BUFFER, "sync points without buffer");

        return !Connection->Failed;
    }

    if (Backbuffer->Pool->Kind != BackbufferPoolKind_Dmabuf) {
        WaylandError(Connection, Window->SyncId, SYNC_SURFACE_ERROR_UNSUPPORTED_BUFFER, "buffer is not dmabuf");
        return false;
    }

    if (!Acquire->Timeline) {
        WaylandError(Connection, Window->SyncId, SYNC_SURFACE_ERROR_NO_ACQUIRE_POINT, "no acquire point");
        return false;
    }

    if (!Release->Timeline) {
        WaylandError(Connection, Window->SyncId, SYNC_SURFACE_ERROR_NO_RELEASE_POINT, "no release point");
        return false;
    }

    if (Acquire->Timeline == Release->Timeline && Acquire->Point >= Release->Point) {
        WaylandError(Connection, Window->SyncId, SYNC_SURFACE_ERROR_CONFLICTING_POINTS, "acquire after release");
        return false;
    }

    if (SyncPointSignaled(Acquire))
        return true;

    int Fd = SyncPointEventfd(Acquire);
    if (Fd < 0)
        return true;

    Connection->SyncWaitFd     = Fd;
    Connection->SyncWaitWindow = ObjectId;
    return false;
}

static void
SyncCommitApply(surface_window* Window)
{
    if (!Window->PendingAcquire.Timeline)
        return;

    SyncMoveRelease(Window->PendingBackbuffer, &Window->PendingRelease);
    SyncPointClear(&Window->PendingAcquire);
}

static void
SyncImportTimeline(connection* Connection, uint32_t ObjectId, uint32_t Id, int Fd)
{
    sync_timeline* Timeline = nullptr;
    for (uint32_t i = 0; i < MAX_SYNC_TIMELINES && !Timeline; ++i) {
        if (!App->SyncTimelines[i].Refs)
            Timeline = &App->SyncTimelines[i];
    }

    drm_syncobj_handle Import{};
    Import.fd = Fd;
    bool Imported = Timeline && ioctl(App->SyncDrmFd, DRM_IOCTL_SYNCOBJ_FD_TO_HANDLE, &Import) == 0;
    IoUringClose(Fd);

    if (!Timeline) {
        WaylandNoMemory(Connection);
        return;
    }

    if (!Imported) {
        WaylandError(Connection, ObjectId, SYNC_MANAGER_ERROR_INVALID_TIMELINE, "cannot import timeline");
        return;
    }

    Timeline->Refs   = 1;
    Timeline->Handle = Import.handle;
    if (!WaylandCreate(Connection, Id, Object_SyncTimeline, 1, Timeline))
        SyncTimelineUnref(Timeline);
}

static void
SyncGetSurface(connection* Connection, uint32_t ObjectId, uint32_t Id, uint32_t WindowId)
{
    surface_window* Window = WindowFromObject(Connection, WindowId);
    if (Window->SyncId) {
        WaylandError(Connection, ObjectId, SYNC_MANAGER_ERROR_SURFACE_EXISTS, "surface already has a syncobj surface");
        return;
    }

    if (WaylandCreate(Connection, Id, Object_SyncSurface, 1, Window))
        Window->SyncId = (uint16_t)Id;
}

static void
DestroySyncTimeline(connection* Connection, uint32_t ObjectId)
{
    SyncTimelineUnref((sync_timeline*)WaylandData(Connection, ObjectId));
    WaylandRemove(Connection, ObjectId);
}

static void
DestroySyncSurface(connection* Connection, uint32_t ObjectId)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    WaylandRemove(Connection, ObjectId);
    if (!Window)
        return;

    Window->SyncId = 0;
    SyncPointClear(&Window->PendingAcquire);
    SyncPointClear(&Window->PendingRelease);
}

static void
SyncSurfaceSetPoint(connection* Connection, uint32_t ObjectId, uint32_t TimelineId, uint64_t Point, bool Acquire)
{
    surface_window* Window = WindowFromObject(Connection, ObjectId);
    if (!Window) {
        WaylandError(Connection, ObjectId, SYNC_SURFACE_ERROR_NO_SURFACE, "surface destroyed");
        return;
    }

    sync_timeline* Timeline = (sync_timeline*)WaylandData(Connection, TimelineId);
    SyncPointSet(Acquire ? &Window->PendingAcquire : &Window->PendingRelease, Timeline, Point);
}

static void
SyncManagerRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case SYNC_MANAGER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case SYNC_MANAGER_GET_SURFACE: {
        uint32_t Id = WaylandUint(Connection, M);
        uint32_t WindowId = WaylandObject(Connection, M, Object_Window);
        if (WaylandEndRequest(Connection, M))
            SyncGetSurface(Connection, M->Object, Id, WindowId);
    } break;

    case SYNC_MANAGER_IMPORT_TIMELINE: {
        uint32_t Id = WaylandUint(Connection, M);
        int Fd = WaylandFd(Connection, M);
        if (!WaylandEndRequest(Connection, M)) {
            if (Fd >= 0)
                IoUringClose(Fd);

            break;
        }

        SyncImportTimeline(Connection, M->Object, Id, Fd);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
SyncTimelineRequest(connection* Connection, wayland_message* M)
{
    if (M->Opcode != SYNC_TIMELINE_DESTROY) {
        WaylandBadMessage(Connection, M);
        return;
    }

    if (WaylandEndRequest(Connection, M))
        DestroySyncTimeline(Connection, M->Object);
}

static void
SyncSurfaceRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case SYNC_SURFACE_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroySyncSurface(Connection, M->Object);
    } break;

    case SYNC_SURFACE_SET_ACQUIRE_POINT:
    case SYNC_SURFACE_SET_RELEASE_POINT: {
        uint32_t TimelineId = WaylandObject(Connection, M, Object_SyncTimeline);
        uint32_t Hi = WaylandUint(Connection, M);
        uint32_t Lo = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M))
            SyncSurfaceSetPoint(Connection, M->Object, TimelineId, ((uint64_t)Hi << 32) | Lo,
                                M->Opcode == SYNC_SURFACE_SET_ACQUIRE_POINT);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}
