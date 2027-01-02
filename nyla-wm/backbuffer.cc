static void
SyncTimelineUnref(sync_timeline* Timeline)
{
    DASSERT(Timeline->Refs);

    if (--Timeline->Refs)
        return;

    drm_syncobj_destroy Destroy{};
    Destroy.handle = Timeline->Handle;
    ioctl(App->SyncDrmFd, DRM_IOCTL_SYNCOBJ_DESTROY, &Destroy);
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

static void
SyncPointSignal(sync_point* Sync)
{
    if (!Sync->Timeline)
        return;

    drm_syncobj_timeline_array Signal{};
    Signal.handles       = (uint64_t)&Sync->Timeline->Handle;
    Signal.points        = (uint64_t)&Sync->Point;
    Signal.count_handles = 1;
    ioctl(App->SyncDrmFd, DRM_IOCTL_SYNCOBJ_TIMELINE_SIGNAL, &Signal);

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

static backbuffer_pool*
CreateBackbufferPool(int Fd, uint32_t Kind)
{
    for (uint32_t i = 0; i < MAX_BACKBUFFER_POOLS; ++i) {
        backbuffer_pool* Pool = &App->BackbufferPools[i];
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

    backbuffer_pool* Pool = &App->BackbufferPools[Slot];
    return Pool->Handle == Handle && Pool->Refs ? Pool : nullptr;
}

static bool
MapBackbufferPool(backbuffer_pool* Pool)
{
    if (Pool->Mapped >= Pool->Size)
        return true;

    DASSERT(App->Stage != FrameStage_Upload && App->Stage != FrameStage_Capture, "remapping a pool that is being copied");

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

static uint8_t*
WindowPixels(surface_window* Window)
{
    backbuffer_pool* Pool = FindBackbufferPool(Window->BackbufferPool);
    if (!Pool || Pool->Kind != BackbufferPoolKind_WaylandShm || !Window->Width || !Window->Height || Window->Stride < (uint64_t)Window->Width * 4)
        return nullptr;

    if (!MapBackbufferPool(Pool) || (uint64_t)Window->Offset + (uint64_t)Window->Stride * Window->Height > Pool->Mapped)
        return nullptr;

    return Pool->Data + Window->Offset;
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

    ++App->DeadPools;
}

static void
WindowSetBackbufferPool(surface_window* Window, backbuffer_pool* Pool)
{
    backbuffer_pool* Previous = FindBackbufferPool(Window->BackbufferPool);
    if (Pool)
        ++Pool->Refs;

    if (Previous)
        UnrefBackbufferPool(Previous);

    Window->BackbufferPool = Pool ? Pool->Handle : 0;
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

    for (uint32_t i = 0; i < App->WindowsCount; ++i) {
        surface_window* Window = &App->Windows[i];
        if (!Window->Handle)
            continue;

        if (Window->PendingBackbuffer == Backbuffer)
            Window->PendingBackbuffer = nullptr;

        if (Window->Backbuffer == Backbuffer)
            Window->Backbuffer = nullptr;
    }

    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        if (App->CaptureSessions[i].Backbuffer == Backbuffer)
            App->CaptureSessions[i].Backbuffer = nullptr;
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
    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, Backbuffer->Id, BACKBUFFER_RELEASE);
    WaylandSubmit(Backbuffer->Connection, Cmd);
}

static bool
FrameRunning()
{
    return App->Stage != FrameStage_None && App->Stage != FrameStage_Flip;
}

static bool
BackbufferPoolBusy(backbuffer_pool* Pool)
{
    return FrameRunning() || Pool->Handle == App->ScanoutShown || Pool->Handle == App->ScanoutPending;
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
        backbuffer_pool* Pool = &App->BackbufferPools[i];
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
    App->Stage = FrameStage_Flip;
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
    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, Id, SHM_FORMAT, WIRE_UINT(SHM_FORMAT_ARGB8888));
    WAYLAND_PUSH(Cmd, Id, SHM_FORMAT, WIRE_UINT(SHM_FORMAT_XRGB8888));
    WaylandSubmit(Connection, Cmd);
}
