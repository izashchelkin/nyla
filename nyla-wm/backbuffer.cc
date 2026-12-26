static void
SyncTimelineUnref(sync_timeline* Timeline)
{
    DASSERT(Timeline->Refs);

    if (--Timeline->Refs)
        return;

    drm_syncobj_destroy Destroy{};
    Destroy.handle = Timeline->Handle;
    ioctl(Wm->SyncDrmFd, DRM_IOCTL_SYNCOBJ_DESTROY, &Destroy);
    *Timeline = sync_timeline{};
}

static void
SyncPointClear(sync_point* Sync)
{
    if (Sync->Timeline)
        SyncTimelineUnref(Sync->Timeline);

    *Sync = sync_point{};
}

static void
SyncPointSet(sync_point* Sync, sync_timeline* Timeline, uint64_t Point)
{
    ++Timeline->Refs;
    SyncPointClear(Sync);
    Sync->Timeline = Timeline;
    Sync->Point    = Point;
}

static bool
SyncPointSignaled(sync_point* Sync)
{
    uint64_t Point = 0;
    drm_syncobj_timeline_array Query{};
    Query.handles       = (uint64_t)&Sync->Timeline->Handle;
    Query.points        = (uint64_t)&Point;
    Query.count_handles = 1;

    return ioctl(Wm->SyncDrmFd, DRM_IOCTL_SYNCOBJ_QUERY, &Query) == 0 && Point >= Sync->Point;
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
    if (ioctl(Wm->SyncDrmFd, DRM_IOCTL_SYNCOBJ_EVENTFD, &Wait) < 0) {
        close(Fd);
        return -1;
    }

    return Fd;
}

static void
SyncPointSignal(sync_point* Sync)
{
    if (!Sync->Timeline)
        return;

    drm_syncobj_timeline_array Signal{};
    Signal.handles       = (uint64_t)&Sync->Timeline->Handle;
    Signal.points        = (uint64_t)&Sync->Point;
    Signal.count_handles = 1;
    ioctl(Wm->SyncDrmFd, DRM_IOCTL_SYNCOBJ_TIMELINE_SIGNAL, &Signal);

    SyncPointClear(Sync);
}

static void
SyncMoveRelease(backbuffer* Backbuffer, sync_point* Release)
{
    sync_point* Held = &Backbuffer->Release;
    bool Covered = Held->Timeline == Release->Timeline && Held->Point <= Release->Point;
    if (Held->Timeline && !Covered)
        SyncPointSignal(Held);

    SyncPointSet(Held, Release->Timeline, Release->Point);
    SyncPointClear(Release);
}

static void
SyncInit(dev_t Device)
{
    if (Wm->SyncDrmFd >= 0)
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

    Wm->SyncDrmFd = Fd;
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
        if (!Wm->SyncTimelines[i].Refs)
            Timeline = &Wm->SyncTimelines[i];
    }

    drm_syncobj_handle Import{};
    Import.fd = Fd;
    bool Imported = Timeline && ioctl(Wm->SyncDrmFd, DRM_IOCTL_SYNCOBJ_FD_TO_HANDLE, &Import) == 0;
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

static backbuffer_pool*
CreateBackbufferPool(int Fd, uint32_t Kind)
{
    for (uint32_t i = 0; i < MAX_BACKBUFFER_POOLS; ++i) {
        backbuffer_pool* Pool = &Wm->BackbufferPools[i];
        if (Pool->Handle)
            continue;

        Pool->Handle = MakeHandle(NextGeneration(), i);
        Pool->Fd = Fd;
        Pool->Kind = Kind;
        Pool->Refs = 1;
        return Pool;
    }

    return nullptr;
}

static backbuffer*
AllocBackbuffer(backbuffer_pool* Pool)
{
    uint32_t Slot = 0;
    while (Slot < Pool->BackbuffersCount && Pool->Backbuffers[Slot].Connection)
        ++Slot;

    if (Slot == POOL_BACKBUFFERS)
        return nullptr;

    backbuffer* Backbuffer = &Pool->Backbuffers[Slot];
    *Backbuffer = backbuffer{};
    Backbuffer->Pool = Pool;
    Pool->BackbuffersCount = (uint16_t)MAX((uint32_t)Pool->BackbuffersCount, Slot + 1);
    return Backbuffer;
}

static backbuffer_pool*
FindBackbufferPool(uint32_t Handle)
{
    uint32_t Slot = HandleSlot(Handle);
    if (!Handle || Slot >= MAX_BACKBUFFER_POOLS)
        return nullptr;

    backbuffer_pool* Pool = &Wm->BackbufferPools[Slot];
    return Pool->Handle == Handle && Pool->Refs ? Pool : nullptr;
}

static bool
MapBackbufferPool(backbuffer_pool* Pool)
{
    if (Pool->Mapped >= Pool->Size)
        return true;

    DASSERT(Wm->Stage != FrameStage_Upload && Wm->Stage != FrameStage_Capture, "remapping a pool that is being copied");

    void* Data = Pool->Data ? mremap(Pool->Data, Pool->Mapped, Pool->Size, MREMAP_MAYMOVE)
                            : mmap(nullptr, Pool->Size, PROT_READ, MAP_SHARED, Pool->Fd, 0);
    if (Data == MAP_FAILED)
        return false;

    if (Pool->Writable)
        munmap(Pool->Writable, Pool->Mapped);

    Pool->Data = (uint8_t*)Data;
    Pool->Writable = nullptr;
    Pool->Mapped = Pool->Size;

    return true;
}

static uint8_t*
MapBackbufferPoolWritable(backbuffer_pool* Pool)
{
    if (!MapBackbufferPool(Pool))
        return nullptr;

    if (!Pool->Writable) {
        void* Data = mmap(nullptr, Pool->Mapped, PROT_READ | PROT_WRITE, MAP_SHARED, Pool->Fd, 0);
        Pool->Faulted = 0;
        Pool->Writable = Data == MAP_FAILED ? nullptr : (uint8_t*)Data;
    }

    return Pool->Writable;
}

static void
ImportBackbufferPool(backbuffer_pool* Pool)
{
    Pool->Imported = true;

    rhi_shared_texture Import{Pool->Fd, Pool->Modifier, Pool->Offset, Pool->Stride};
    Pool->Texture = RhiImportTexture("Client", Pool->Width, Pool->Height, TextureUsage_ShaderSampled, CLIENT_FORMAT,
                                     &Import);
    if (!Pool->Texture) {
        LOG("nyla-wm: cannot import dmabuf %ux%u modifier 0x%" PRIx64, Pool->Width, Pool->Height, Pool->Modifier);
        return;
    }

    Pool->Sampled = RhiCreateSampledTextureView("Client", Pool->Texture, TextureFormatNone);
}

static void
ResetBackbufferPool(backbuffer_pool* Pool)
{
    IoUringClose(Pool->Fd);
    backbuffer* Backbuffers = Pool->Backbuffers;
    *Pool = backbuffer_pool{};
    Pool->Backbuffers = Backbuffers;
}

static void
UnrefBackbufferPool(backbuffer_pool* Pool)
{
    DASSERT(Pool->Refs);

    if (--Pool->Refs)
        return;

    if (!Pool->Data && !Pool->Texture) {
        ResetBackbufferPool(Pool);
        return;
    }

    ++Wm->DeadPools;
}

static void
DestroyBackbufferPool(connection* Connection, uint32_t Id)
{
    UnrefBackbufferPool((backbuffer_pool*)WaylandData(Connection, Id));
    WaylandRemove(Connection, Id);
}

static void
DestroyBackbuffer(connection* Connection, uint32_t Id)
{
    backbuffer* Backbuffer = (backbuffer*)WaylandData(Connection, Id);

    for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
        surface_window* Window = &Wm->Windows[i];
        if (!Window->Handle)
            continue;

        if (Window->PendingBackbuffer == Backbuffer)
            Window->PendingBackbuffer = nullptr;

        if (Window->Backbuffer == Backbuffer) {
            Window->Backbuffer = nullptr;
            Wm->RenderDirty = true;
        }
    }

    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        if (Wm->CaptureSessions[i].Backbuffer == Backbuffer)
            Wm->CaptureSessions[i].Backbuffer = nullptr;
    }

    SyncPointSignal(&Backbuffer->Release);

    backbuffer_pool* Pool = Backbuffer->Pool;
    *Backbuffer = backbuffer{};
    UnrefBackbufferPool(Pool);
    WaylandRemove(Connection, Id);
}

static void
ReleaseBackbuffer(backbuffer* Backbuffer)
{
    Backbuffer->Flags &= ~BACKBUFFER_RELEASE_PENDING;
    SyncPointSignal(&Backbuffer->Release);
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, Backbuffer->Id, BACKBUFFER_RELEASE);
    WaylandSubmit(Backbuffer->Connection, Cmd);
}

static bool
FrameRunning()
{
    return Wm->Stage != FrameStage_None && Wm->Stage != FrameStage_Flip;
}

static bool
BackbufferPoolBusy(backbuffer_pool* Pool)
{
    return FrameRunning() || Pool->Handle == Wm->ScanoutShown || Pool->Handle == Wm->ScanoutPending;
}

static void
RetireBackbuffer(backbuffer* Backbuffer)
{
    if (BackbufferPoolBusy(Backbuffer->Pool))
        Backbuffer->Flags |= BACKBUFFER_RELEASE_PENDING;
    else
        ReleaseBackbuffer(Backbuffer);
}

static void
ReleaseRetiredBackbuffers()
{
    for (uint32_t i = 0; i < MAX_BACKBUFFER_POOLS; ++i) {
        backbuffer_pool* Pool = &Wm->BackbufferPools[i];
        if (!Pool->Handle || BackbufferPoolBusy(Pool))
            continue;

        for (uint32_t j = 0; j < Pool->BackbuffersCount; ++j) {
            backbuffer* Backbuffer = &Pool->Backbuffers[j];
            if (Backbuffer->Flags & BACKBUFFER_RELEASE_PENDING)
                ReleaseBackbuffer(Backbuffer);
        }
    }
}

static void
FinishFrame()
{
    Wm->Stage = FrameStage_Flip;
    ReleaseRetiredBackbuffers();
}

static void
BackbufferRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case BACKBUFFER_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyBackbuffer(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ShmPoolRequest(connection* Connection, wayland_message* M)
{
    backbuffer_pool* Pool = (backbuffer_pool*)WaylandData(Connection, M->Object);

    switch (M->Opcode) {
    case SHM_POOL_CREATE_BUFFER: {
        uint32_t Id = WaylandUint(Connection, M);
        int32_t Offset = WaylandInt(Connection, M);
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        int32_t Stride = WaylandInt(Connection, M);
        uint32_t Format = WaylandUint(Connection, M);
        if (!WaylandEndRequest(Connection, M))
            break;

        if (Format != SHM_FORMAT_ARGB8888 && Format != SHM_FORMAT_XRGB8888) {
            WaylandError(Connection, M->Object, SHM_ERROR_INVALID_FORMAT, "invalid format 0x%x", Format);
            break;
        }

        if (Offset < 0 || Width <= 0 || Height <= 0 || Stride < (int64_t)Width * 4 ||
            (uint64_t)Offset + (uint64_t)Stride * (uint64_t)Height > Pool->Size) {
            WaylandError(Connection, M->Object, SHM_ERROR_INVALID_STRIDE, "invalid buffer layout");
            break;
        }

        backbuffer* Backbuffer = AllocBackbuffer(Pool);
        if (!Backbuffer) {
            WaylandNoMemory(Connection);
            break;
        }

        if (!WaylandCreate(Connection, Id, Object_Backbuffer, 1, Backbuffer))
            break;

        Backbuffer->Connection = Connection;
        Backbuffer->Id = Id;
        Backbuffer->Offset = (uint32_t)Offset;
        Backbuffer->Width = (uint32_t)Width;
        Backbuffer->Height = (uint32_t)Height;
        Backbuffer->Stride = (uint32_t)Stride;
        Backbuffer->Format = Format;
        ++Pool->Refs;
    } break;

    case SHM_POOL_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyBackbufferPool(Connection, M->Object);
    } break;

    case SHM_POOL_RESIZE: {
        int32_t Size = WaylandInt(Connection, M);
        if (!WaylandEndRequest(Connection, M))
            break;

        if (Size <= 0 || (uint32_t)Size < Pool->Size) {
            WaylandError(Connection, M->Object, SHM_ERROR_INVALID_STRIDE, "pools can only grow");
            break;
        }

        Pool->Size = (uint32_t)Size;
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
ShmRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case SHM_CREATE_POOL: {
        uint32_t Id = WaylandUint(Connection, M);
        int Fd = WaylandFd(Connection, M);
        int32_t Size = WaylandInt(Connection, M);
        if (!WaylandEndRequest(Connection, M)) {
            if (Fd >= 0)
                IoUringClose(Fd);

            break;
        }

        if (Size <= 0) {
            IoUringClose(Fd);
            WaylandError(Connection, M->Object, SHM_ERROR_INVALID_STRIDE, "invalid pool size %d", Size);
            break;
        }

        backbuffer_pool* Pool = CreateBackbufferPool(Fd, BackbufferPoolKind_WaylandShm);
        if (!Pool) {
            IoUringClose(Fd);
            WaylandNoMemory(Connection);
            break;
        }

        Pool->Size = (uint32_t)Size;
        if (!WaylandCreate(Connection, Id, Object_ShmPool, WaylandVersion(Connection, M->Object), Pool))
            UnrefBackbufferPool(Pool);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
BindShm(connection* Connection, uint32_t Id)
{
    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, Id, SHM_FORMAT, WIRE_UINT(SHM_FORMAT_ARGB8888));
    WAYLAND_PUSH(Cmd, Id, SHM_FORMAT, WIRE_UINT(SHM_FORMAT_XRGB8888));
    WaylandSubmit(Connection, Cmd);
}

static bool
DmabufSupported(uint32_t Format, uint64_t Modifier)
{
    for (uint32_t i = 0; i < Wm->DmabufFormatsCount; ++i) {
        dmabuf_format* Entry = &Wm->DmabufFormats[i];
        if (Entry->Format == Format && Entry->Modifier == Modifier)
            return true;
    }

    return false;
}

static void
DestroyDmabufParams(connection* Connection, uint32_t Id)
{
    dmabuf_params* Params = (dmabuf_params*)WaylandData(Connection, Id);
    if (Params->Added)
        IoUringClose(Params->Fd);

    *Params = dmabuf_params{};
    WaylandRemove(Connection, Id);
}

static uint32_t
CreateDmabufBackbuffer(connection* Connection, uint32_t ParamsId, uint32_t Id, int32_t Width, int32_t Height,
                       uint32_t Format, uint32_t Flags)
{
    dmabuf_params* Params = (dmabuf_params*)WaylandData(Connection, ParamsId);

    if (Params->Consumed) {
        WaylandError(Connection, ParamsId, DMABUF_PARAMS_ERROR_ALREADY_USED, "params already used");
        return 0;
    }

    Params->Consumed = true;

    if (!Params->Added) {
        WaylandError(Connection, ParamsId, DMABUF_PARAMS_ERROR_INCOMPLETE, "no plane added");
        return 0;
    }

    if (Width <= 0 || Height <= 0 || Width > MAX_CONFIGURE_SIZE || Height > MAX_CONFIGURE_SIZE) {
        WaylandError(Connection, ParamsId, DMABUF_PARAMS_ERROR_INVALID_DIMENSIONS, "invalid size %dx%d", Width,
                     Height);
        return 0;
    }

    if (Flags || !DmabufSupported(Format, Params->Modifier)) {
        WaylandError(Connection, ParamsId, DMABUF_PARAMS_ERROR_INVALID_FORMAT,
                     "unsupported format 0x%x modifier 0x%" PRIx64, Format, Params->Modifier);
        return 0;
    }

    backbuffer_pool* Pool = CreateBackbufferPool(Params->Fd, BackbufferPoolKind_Dmabuf);
    if (!Pool) {
        WaylandNoMemory(Connection);
        return 0;
    }

    Pool->Format   = Format;
    Pool->Width    = (uint32_t)Width;
    Pool->Height   = (uint32_t)Height;
    Pool->Offset   = Params->Offset;
    Pool->Stride   = Params->Stride;
    Pool->Modifier = Params->Modifier;
    Params->Added = false;

    backbuffer* Backbuffer = AllocBackbuffer(Pool);
    DASSERT(Backbuffer);

    if (Id) {
        Id = WaylandCreate(Connection, Id, Object_Backbuffer, 1, Backbuffer) ? Id : 0;
    } else {
        Id = WaylandCreateServer(Connection, Object_Backbuffer, 1, Backbuffer);
    }

    if (!Id) {
        UnrefBackbufferPool(Pool);
        return 0;
    }

    Backbuffer->Connection = Connection;
    Backbuffer->Id = Id;
    Backbuffer->Width = (uint32_t)Width;
    Backbuffer->Height = (uint32_t)Height;
    Backbuffer->Format = Format;

    return Id;
}

static void
DmabufParamsRequest(connection* Connection, wayland_message* M)
{
    dmabuf_params* Params = (dmabuf_params*)WaylandData(Connection, M->Object);

    switch (M->Opcode) {
    case DMABUF_PARAMS_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            DestroyDmabufParams(Connection, M->Object);
    } break;

    case DMABUF_PARAMS_ADD: {
        int Fd = WaylandFd(Connection, M);
        uint32_t Plane = WaylandUint(Connection, M);
        uint32_t Offset = WaylandUint(Connection, M);
        uint32_t Stride = WaylandUint(Connection, M);
        uint32_t ModifierHi = WaylandUint(Connection, M);
        uint32_t ModifierLo = WaylandUint(Connection, M);

        if (!WaylandEndRequest(Connection, M)) {
            if (Fd >= 0)
                IoUringClose(Fd);

            break;
        }

        if (Params->Consumed) {
            IoUringClose(Fd);
            WaylandError(Connection, M->Object, DMABUF_PARAMS_ERROR_ALREADY_USED, "params already used");
            break;
        }

        if (Plane != 0) {
            IoUringClose(Fd);
            WaylandError(Connection, M->Object, DMABUF_PARAMS_ERROR_PLANE_IDX, "only one plane is supported");
            break;
        }

        if (Params->Added) {
            IoUringClose(Fd);
            WaylandError(Connection, M->Object, DMABUF_PARAMS_ERROR_PLANE_SET, "plane already set");
            break;
        }

        Params->Added = true;
        Params->Fd = Fd;
        Params->Offset = Offset;
        Params->Stride = Stride;
        Params->Modifier = ((uint64_t)ModifierHi << 32) | ModifierLo;
    } break;

    case DMABUF_PARAMS_CREATE: {
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        uint32_t Format = WaylandUint(Connection, M);
        uint32_t Flags = WaylandUint(Connection, M);
        if (!WaylandEndRequest(Connection, M))
            break;

        uint32_t Id = CreateDmabufBackbuffer(Connection, M->Object, 0, Width, Height, Format, Flags);
        if (!Id)
            break;

        wayland_buffer* Cmd = &Wm->WaylandCmd;
        WAYLAND_PUSH(Cmd, M->Object, DMABUF_PARAMS_CREATED, WIRE_UINT(Id));
        WaylandSubmit(Connection, Cmd);
    } break;

    case DMABUF_PARAMS_CREATE_IMMED: {
        if (!WaylandRequireVersion(Connection, M, 2))
            break;

        uint32_t Id = WaylandUint(Connection, M);
        int32_t Width = WaylandInt(Connection, M);
        int32_t Height = WaylandInt(Connection, M);
        uint32_t Format = WaylandUint(Connection, M);
        uint32_t Flags = WaylandUint(Connection, M);
        if (!WaylandEndRequest(Connection, M))
            break;

        if (!Id) {
            WaylandBadMessage(Connection, M);
            break;
        }

        CreateDmabufBackbuffer(Connection, M->Object, Id, Width, Height, Format, Flags);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
DmabufSendFeedback(connection* Connection, uint32_t Id)
{
    uint16_t Indices[MAX_DMABUF_FORMATS];
    uint16_t Scanout[MAX_DMABUF_FORMATS];
    uint32_t ScanoutCount = 0;
    for (uint32_t i = 0; i < Wm->DmabufFormatsCount; ++i) {
        Indices[i] = (uint16_t)i;
        if (Wm->DmabufScanout[i])
            Scanout[ScanoutCount++] = (uint16_t)i;
    }

    uint32_t TableSize = Wm->DmabufFormatsCount * (uint32_t)sizeof(dmabuf_format);
    uint32_t IndicesSize = Wm->DmabufFormatsCount * (uint32_t)sizeof(uint16_t);
    uint32_t DeviceSize = (uint32_t)sizeof(dev_t);

    wayland_buffer* Cmd = &Wm->WaylandCmd;
    WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_FORMAT_TABLE, WIRE_FD(Wm->DmabufTableFd), WIRE_UINT(TableSize));
    WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_MAIN_DEVICE, WIRE_ARRAY(&Wm->DmabufDevice, DeviceSize));

    if (ScanoutCount) {
        WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_TRANCHE_TARGET_DEVICE,
                     WIRE_ARRAY(&Wm->DmabufDevice, DeviceSize));
        WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_TRANCHE_FLAGS, WIRE_UINT(DMABUF_FEEDBACK_TRANCHE_FLAG_SCANOUT));
        WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_TRANCHE_FORMATS,
                     WIRE_ARRAY(Scanout, ScanoutCount * (uint32_t)sizeof(uint16_t)));
        WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_TRANCHE_DONE);
    }

    WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_TRANCHE_TARGET_DEVICE,
                 WIRE_ARRAY(&Wm->DmabufDevice, DeviceSize));
    WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_TRANCHE_FLAGS, WIRE_UINT(0));
    WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_TRANCHE_FORMATS, WIRE_ARRAY(Indices, IndicesSize));
    WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_TRANCHE_DONE);
    WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_DONE);
    WaylandSubmit(Connection, Cmd);
}

static void
DmabufFeedbackRequest(connection* Connection, wayland_message* M)
{
    switch (M->Opcode) {
    case DMABUF_FEEDBACK_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
DmabufRequest(connection* Connection, wayland_message* M)
{
    uint32_t Version = WaylandVersion(Connection, M->Object);

    switch (M->Opcode) {
    case DMABUF_DESTROY: {
        if (WaylandEndRequest(Connection, M))
            WaylandRemove(Connection, M->Object);
    } break;

    case DMABUF_CREATE_PARAMS: {
        uint32_t Id = WaylandUint(Connection, M);
        if (!WaylandEndRequest(Connection, M))
            break;

        dmabuf_params* Params = nullptr;

        for (uint32_t i = 0; i < COUNT(Wm->DmabufParams) && !Params; ++i) {
            if (!Wm->DmabufParams[i].Used)
                Params = &Wm->DmabufParams[i];
        }

        if (!Params) {
            WaylandNoMemory(Connection);
            break;
        }

        if (!WaylandCreate(Connection, Id, Object_DmabufParams, Version, Params))
            break;

        *Params = dmabuf_params{};
        Params->Used = true;
    } break;

    case DMABUF_GET_DEFAULT_FEEDBACK: {
        if (!WaylandRequireVersion(Connection, M, 4))
            break;

        uint32_t Id = WaylandUint(Connection, M);
        if (WaylandEndRequest(Connection, M) && WaylandCreate(Connection, Id, Object_DmabufFeedback, Version, nullptr))
            DmabufSendFeedback(Connection, Id);
    } break;

    case DMABUF_GET_SURFACE_FEEDBACK: {
        if (!WaylandRequireVersion(Connection, M, 4))
            break;

        uint32_t Id = WaylandUint(Connection, M);
        WaylandObject(Connection, M, Object_Window);
        if (WaylandEndRequest(Connection, M) && WaylandCreate(Connection, Id, Object_DmabufFeedback, Version, nullptr))
            DmabufSendFeedback(Connection, Id);
    } break;

    default: {
        WaylandBadMessage(Connection, M);
    } break;
    }
}

static void
BindDmabuf(connection* Connection, uint32_t Id)
{
    uint32_t Version = WaylandVersion(Connection, Id);
    if (Version >= 4)
        return;

    wayland_buffer* Cmd = &Wm->WaylandCmd;
    for (uint32_t i = 0; i < Wm->DmabufFormatsCount; ++i) {
        dmabuf_format* Entry = &Wm->DmabufFormats[i];

        if (Version >= DMABUF_MODIFIER_SINCE) {
            WAYLAND_PUSH(Cmd, Id, DMABUF_MODIFIER, WIRE_UINT(Entry->Format),
                         WIRE_UINT((uint32_t)(Entry->Modifier >> 32)), WIRE_UINT((uint32_t)Entry->Modifier));
        } else if (!i || Wm->DmabufFormats[i - 1].Format != Entry->Format) {
            WAYLAND_PUSH(Cmd, Id, DMABUF_FORMAT, WIRE_UINT(Entry->Format));
        }

        WaylandSubmit(Connection, Cmd);
    }
}

static void
DmabufEnable(dev_t Device)
{
    uint32_t Size = Wm->DmabufFormatsCount * (uint32_t)sizeof(dmabuf_format);
    int Fd = memfd_create("nyla-wm-dmabuf-formats", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    ASSERT_ALWAYS(Fd >= 0 && write(Fd, Wm->DmabufFormats, Size) == (ssize_t)Size);
    fcntl(Fd, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL);

    Wm->DmabufTableFd = Fd;
    Wm->DmabufDevice = Device;
    WaylandEnableGlobal(Object_Dmabuf);
    SyncInit(Device);
}

static void
DmabufResendFeedback()
{
    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        connection* Connection = &Wm->Connections[i];
        if (!Connection->Used || Connection->Failed)
            continue;

        for (uint32_t Id = 0; (Id = WaylandNextOf(Connection, Object_DmabufFeedback, Id));)
            DmabufSendFeedback(Connection, Id);
    }
}

static void
DmabufUpdateScanout()
{
    bool Changed = false;
    for (uint32_t i = 0; i < Wm->DmabufFormatsCount; ++i) {
        bool Scanout = false;
        for (uint32_t j = 0; Kms && j < Kms->ModifiersCount && !Scanout; ++j)
            Scanout = Kms->Modifiers[j] == Wm->DmabufFormats[i].Modifier;

        Changed = Changed || Scanout != Wm->DmabufScanout[i];
        Wm->DmabufScanout[i] = Scanout;
    }

    if (Changed)
        DmabufResendFeedback();
}

static void
DmabufInit()
{
    uint64_t Modifiers[MAX_DMABUF_FORMATS / 2];
    uint32_t Count = RhiGetImportModifiers(CLIENT_FORMAT, TextureUsage_ShaderSampled, Modifiers, COUNT(Modifiers));

    uint32_t Major = 0;
    uint32_t Minor = 0;
    if (!Count || !RhiGetDrmDevice(&Major, &Minor))
        return;

    uint32_t Formats[] = {DRM_FORMAT_XRGB8888, DRM_FORMAT_ARGB8888};
    for (uint32_t i = 0; i < COUNT(Formats); ++i) {
        for (uint32_t j = 0; j < Count; ++j)
            Wm->DmabufFormats[Wm->DmabufFormatsCount++] = dmabuf_format{Formats[i], 0, Modifiers[j]};
    }

    DmabufUpdateScanout();
    DmabufEnable(makedev(Major, Minor));
}
