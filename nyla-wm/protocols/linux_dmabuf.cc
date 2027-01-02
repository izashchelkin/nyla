static bool
DmabufSupported(uint32_t Format, uint64_t Modifier)
{
    for (uint32_t i = 0; i < App->DmabufFormatsCount; ++i) {
        dmabuf_format* Entry = &App->DmabufFormats[i];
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

        wayland_buffer* Cmd = &App->WaylandCmd;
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
    for (uint32_t i = 0; i < App->DmabufFormatsCount; ++i) {
        Indices[i] = (uint16_t)i;
        if (App->DmabufScanout[i])
            Scanout[ScanoutCount++] = (uint16_t)i;
    }

    uint32_t TableSize = App->DmabufFormatsCount * (uint32_t)sizeof(dmabuf_format);
    uint32_t IndicesSize = App->DmabufFormatsCount * (uint32_t)sizeof(uint16_t);
    uint32_t DeviceSize = (uint32_t)sizeof(dev_t);

    wayland_buffer* Cmd = &App->WaylandCmd;
    WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_FORMAT_TABLE, WIRE_FD(App->DmabufTableFd), WIRE_UINT(TableSize));
    WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_MAIN_DEVICE, WIRE_ARRAY(&App->DmabufDevice, DeviceSize));

    if (ScanoutCount) {
        WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_TRANCHE_TARGET_DEVICE,
                     WIRE_ARRAY(&App->DmabufDevice, DeviceSize));
        WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_TRANCHE_FLAGS, WIRE_UINT(DMABUF_FEEDBACK_TRANCHE_FLAG_SCANOUT));
        WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_TRANCHE_FORMATS,
                     WIRE_ARRAY(Scanout, ScanoutCount * (uint32_t)sizeof(uint16_t)));
        WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_TRANCHE_DONE);
    }

    WAYLAND_PUSH(Cmd, Id, DMABUF_FEEDBACK_TRANCHE_TARGET_DEVICE,
                 WIRE_ARRAY(&App->DmabufDevice, DeviceSize));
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

        for (uint32_t i = 0; i < COUNT(App->DmabufParams) && !Params; ++i) {
            if (!App->DmabufParams[i].Used)
                Params = &App->DmabufParams[i];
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

    wayland_buffer* Cmd = &App->WaylandCmd;
    for (uint32_t i = 0; i < App->DmabufFormatsCount; ++i) {
        dmabuf_format* Entry = &App->DmabufFormats[i];

        if (Version >= DMABUF_MODIFIER_SINCE) {
            WAYLAND_PUSH(Cmd, Id, DMABUF_MODIFIER, WIRE_UINT(Entry->Format),
                         WIRE_UINT((uint32_t)(Entry->Modifier >> 32)), WIRE_UINT((uint32_t)Entry->Modifier));
        } else if (!i || App->DmabufFormats[i - 1].Format != Entry->Format) {
            WAYLAND_PUSH(Cmd, Id, DMABUF_FORMAT, WIRE_UINT(Entry->Format));
        }

        WaylandSubmit(Connection, Cmd);
    }
}

static void
DmabufResendFeedback()
{
    for (uint32_t i = 0; i < MAX_CONNECTIONS; ++i) {
        connection* Connection = &App->Connections[i];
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
    for (uint32_t i = 0; i < App->DmabufFormatsCount; ++i) {
        bool Scanout = false;
        for (uint32_t j = 0; j < App->Kms.ModifiersCount && !Scanout; ++j)
            Scanout = App->Kms.Modifiers[j] == App->DmabufFormats[i].Modifier;

        Changed = Changed || Scanout != App->DmabufScanout[i];
        App->DmabufScanout[i] = Scanout;
    }

    if (Changed)
        DmabufResendFeedback();
}

static void
DmabufEnable(dev_t Device)
{
    uint32_t Size = App->DmabufFormatsCount * (uint32_t)sizeof(dmabuf_format);
    int Fd = memfd_create("nyla-wm-dmabuf-formats", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    ASSERT_ALWAYS(Fd >= 0 && write(Fd, App->DmabufFormats, Size) == (ssize_t)Size);
    fcntl(Fd, F_ADD_SEALS, F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_WRITE | F_SEAL_SEAL);

    App->DmabufTableFd = Fd;
    App->DmabufDevice = Device;
    WaylandEnableGlobal(Object_Dmabuf);
    SyncInit(Device);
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
            App->DmabufFormats[App->DmabufFormatsCount++] = dmabuf_format{Formats[i], 0, Modifiers[j]};
    }

    DmabufUpdateScanout();
    DmabufEnable(makedev(Major, Minor));
}
