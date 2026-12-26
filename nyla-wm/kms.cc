static uint32_t
DisplayRefresh(drm_mode_modeinfo* Mode)
{
    uint64_t Pixels = (uint64_t)Mode->htotal * Mode->vtotal;
    if (!Pixels)
        return 0;

    uint64_t Refresh = ((uint64_t)Mode->clock * 1000000 + Pixels / 2) / Pixels;
    if (Mode->flags & DRM_MODE_FLAG_INTERLACE)
        Refresh *= 2;

    if (Mode->flags & DRM_MODE_FLAG_DBLSCAN)
        Refresh /= 2;

    if (Mode->vscan > 1)
        Refresh /= Mode->vscan;

    return (uint32_t)Refresh;
}

static drm_mode_modeinfo*
DisplayMode(display_connector* Connector, uint32_t Width, uint32_t Height)
{
    drm_mode_modeinfo* Best = nullptr;
    for (uint32_t i = 0; i < Connector->ModesCount; ++i) {
        drm_mode_modeinfo* Mode = &Connector->Modes[i];
        if (Mode->flags & DRM_MODE_FLAG_INTERLACE)
            continue;

        if (Width && (Mode->hdisplay != Width || Mode->vdisplay != Height))
            continue;

        bool Preferred = Mode->type & DRM_MODE_TYPE_PREFERRED;
        bool BestPreferred = Best && (Best->type & DRM_MODE_TYPE_PREFERRED);
        if (!Best || (!Width && Preferred && !BestPreferred) ||
            ((Width || Preferred == BestPreferred) &&
             ((uint32_t)Mode->hdisplay * Mode->vdisplay > (uint32_t)Best->hdisplay * Best->vdisplay ||
              (Mode->hdisplay == Best->hdisplay && Mode->vdisplay == Best->vdisplay && DisplayRefresh(Mode) > DisplayRefresh(Best)))))
            Best = Mode;
    }

    return Best;
}

static bool
DisplayPlan(display_connector* Connectors, uint32_t Count, bool Mirror, display_plan* Plan)
{
    display_connector* First = nullptr;
    display_connector* Second = nullptr;
    for (uint32_t i = 0; i < Count; ++i) {
        display_connector* Connector = &Connectors[i];
        if (!Connector->Crtcs || !DisplayMode(Connector, 0, 0))
            continue;

        if (!First || (First->Internal && !Connector->Internal))
            First = Connector;
    }

    if (!First)
        return false;

    if (Mirror) {
        for (uint32_t i = 0; i < Count; ++i) {
            display_connector* Connector = &Connectors[i];
            if (Connector == First || !Connector->Crtcs || !DisplayMode(Connector, 0, 0))
                continue;

            if (!Second || (!Second->Internal && Connector->Internal))
                Second = Connector;
        }

        if (!Second)
            return false;
    }

    drm_mode_modeinfo* Mode = DisplayMode(First, 0, 0);
    drm_mode_modeinfo* OtherMode = nullptr;
    if (Second) {
        Mode = nullptr;
        for (uint32_t i = 0; i < First->ModesCount; ++i) {
            drm_mode_modeinfo* Candidate = &First->Modes[i];
            drm_mode_modeinfo* Other = DisplayMode(Second, Candidate->hdisplay, Candidate->vdisplay);
            if (!Other || (Candidate->flags & DRM_MODE_FLAG_INTERLACE))
                continue;

            if (!Mode || (uint32_t)Candidate->hdisplay * Candidate->vdisplay > (uint32_t)Mode->hdisplay * Mode->vdisplay ||
                (Candidate->hdisplay == Mode->hdisplay && Candidate->vdisplay == Mode->vdisplay && DisplayRefresh(Candidate) > DisplayRefresh(Mode))) {
                Mode = Candidate;
                OtherMode = Other;
            }
        }
    }

    if (!Mode)
        return false;

    uint32_t A = CRTC_MASK_BITS;
    uint32_t B = CRTC_MASK_BITS;
    for (uint32_t i = 0; i < CRTC_MASK_BITS && A == CRTC_MASK_BITS; ++i) {
        uint32_t Index = (i + First->CurrentCrtc) % CRTC_MASK_BITS;
        if (!(First->Crtcs & (1u << Index)))
            continue;

        if (!Second) {
            A = Index;
            break;
        }

        for (uint32_t j = 0; j < CRTC_MASK_BITS; ++j) {
            if (j != Index && (Second->Crtcs & (1u << j))) {
                A = Index;
                B = j;
                break;
            }
        }
    }

    if (A == CRTC_MASK_BITS)
        return false;

    *Plan = display_plan{};
    Plan->Count = Second ? 2 : 1;
    Plan->Assignments[0] = display_assignment{First->Id, A, *Mode};
    if (Second)
        Plan->Assignments[1] = display_assignment{Second->Id, B, *OtherMode};

    uint32_t Dpi = ScreenDpi(Mode->hdisplay, First->MmWidth);
    Plan->Screen = screen_info{Mode->hdisplay, Mode->vdisplay, DisplayRefresh(Mode), First->MmWidth,
                               First->MmHeight, First->Subpixel, Dpi * 120 / 96};

    return true;
}

static void
KmsRestoreTty()
{
    vt_mode Mode{};
    Mode.mode = VT_AUTO;
    ioctl(Kms->Tty, VT_SETMODE, &Mode);
    ioctl(Kms->Tty, KDSKBMODE, Kms->KeyboardMode);
    ioctl(Kms->Tty, KDSETMODE, KD_TEXT);
    tcflush(Kms->Tty, TCIFLUSH);
}

static void
OnFatalSignal(int Signal)
{
    KmsRestoreTty();
    signal(Signal, SIG_DFL);
    raise(Signal);
}

static void
ReapChildren()
{
    int Status = 0;
    while (waitpid(-1, &Status, WNOHANG) > 0)
        continue;
}

static void
ReadSignals()
{
    signalfd_siginfo Signal{};
    while (read(Wm->SignalFd, &Signal, sizeof(Signal)) == sizeof(Signal)) {
        if (Signal.ssi_signo != SIGCHLD)
            exit(0);

        ReapChildren();
    }
}

static void
KmsPrepare()
{
    Kms = PUSH_ALLOC(&PermanentAlloc, kms, 1);
    *Kms = kms{};
    Kms->Fd = -1;
    Kms->Tty = -1;
    Kms->KeyboardMode = K_UNICODE;

    sigset_t Set;
    sigemptyset(&Set);
    sigaddset(&Set, KMS_RELEASE_SIGNAL);
    sigaddset(&Set, KMS_ACQUIRE_SIGNAL);
    sigprocmask(SIG_BLOCK, &Set, nullptr);
    Kms->Signals = signalfd(-1, &Set, SFD_CLOEXEC | SFD_NONBLOCK);
    ASSERT_ALWAYS(Kms->Signals >= 0);
}

static void
KmsInitTty()
{
    struct stat Info{};
    ASSERT_ALWAYS(fstat(STDIN_FILENO, &Info) == 0 && S_ISCHR(Info.st_mode) && major(Info.st_rdev) == 4 &&
                      minor(Info.st_rdev) >= 1 && minor(Info.st_rdev) <= 63,
                  "nyla-wm must run on a virtual terminal");

    uint32_t Vt = minor(Info.st_rdev);
    vt_stat State{};
    ASSERT_ALWAYS(ioctl(STDIN_FILENO, VT_GETSTATE, &State) == 0);

    if (State.v_active != Vt) {
        LOG("nyla-wm kms: waiting for VT %u to become active", Vt);
        InputSetSuspended(true);

        while (State.v_active != Vt) {
            pollfd Signals{Wm->SignalFd, POLLIN, 0};
            if (poll(&Signals, 1, 100) > 0)
                ReadSignals();

            ASSERT_ALWAYS(ioctl(STDIN_FILENO, VT_GETSTATE, &State) == 0);
        }

        InputSetSuspended(false);
    }

    Kms->Tty = STDIN_FILENO;

    int KeyboardMode = K_UNICODE;
    ioctl(Kms->Tty, KDGKBMODE, &KeyboardMode);
    Kms->KeyboardMode = KeyboardMode == K_OFF ? K_UNICODE : KeyboardMode;

    int Fatal[] = {SIGSEGV, SIGILL, SIGABRT, SIGFPE, SIGTRAP};

    for (uint32_t i = 0; i < COUNT(Fatal); ++i)
        signal(Fatal[i], OnFatalSignal);

    atexit(KmsRestoreTty);

    vt_mode Mode{};
    Mode.mode = VT_PROCESS;
    Mode.relsig = KMS_RELEASE_SIGNAL;
    Mode.acqsig = KMS_ACQUIRE_SIGNAL;
    ASSERT_ALWAYS(ioctl(Kms->Tty, VT_SETMODE, &Mode) == 0, "VT_SETMODE failed: %s", strerror(errno));
    ASSERT_ALWAYS(ioctl(Kms->Tty, KDSETMODE, KD_GRAPHICS) == 0, "KDSETMODE failed: %s", strerror(errno));
    ASSERT_ALWAYS(ioctl(Kms->Tty, KDSKBMODE, K_OFF) == 0, "KDSKBMODE failed: %s", strerror(errno));
    tcflush(Kms->Tty, TCIFLUSH);

    Kms->Active = true;
}

static int
KmsOpenCard(uint32_t Major, uint32_t Minor)
{
    DIR* Directory = opendir("/dev/dri");
    ASSERT_ALWAYS(Directory, "cannot list /dev/dri");

    int Fd = -1;

    while (dirent* Entry = readdir(Directory)) {
        if (strncmp(Entry->d_name, "card", 4) != 0)
            continue;

        char Path[300];
        snprintf(Path, sizeof(Path), "/dev/dri/%s", Entry->d_name);

        struct stat Info{};
        if (stat(Path, &Info) != 0 || major(Info.st_rdev) != Major || minor(Info.st_rdev) != Minor)
            continue;

        Fd = open(Path, O_RDWR | O_CLOEXEC);
        ASSERT_ALWAYS(Fd >= 0, "cannot open %s: %s", Path, strerror(errno));
        break;
    }

    closedir(Directory);

    return Fd;
}

static uint64_t
KmsHashBytes(uint64_t Hash, uint8_t* Bytes, size_t Size)
{
    for (size_t i = 0; i < Size; ++i)
        Hash = (Hash ^ Bytes[i]) * 1099511628211ull;

    return Hash;
}

static bool
KmsReadConnectors(alloc* Scratch, display_connector* Candidates, uint32_t* Count, uint64_t* Topology, bool Probe)
{
    uint32_t Connectors[KMS_CONNECTORS];
    drm_mode_card_res Resources{};
    if (ioctl(Kms->Fd, DRM_IOCTL_MODE_GETRESOURCES, &Resources) != 0)
        return false;

    Resources.count_fbs = 0;
    Resources.count_encoders = 0;
    Resources.count_connectors = MIN(Resources.count_connectors, (uint32_t)COUNT(Connectors));
    Resources.count_crtcs = MIN(Resources.count_crtcs, (uint32_t)COUNT(Kms->Crtcs));
    Resources.connector_id_ptr = (uint64_t)(uintptr_t)Connectors;
    Resources.crtc_id_ptr = (uint64_t)(uintptr_t)Kms->Crtcs;
    if (ioctl(Kms->Fd, DRM_IOCTL_MODE_GETRESOURCES, &Resources) != 0)
        return false;

    Kms->CrtcsCount = MIN(Resources.count_crtcs, (uint32_t)COUNT(Kms->Crtcs));
    *Count = 0;
    *Topology = 14695981039346656037ull;
    for (uint32_t i = 0; i < MIN(Resources.count_connectors, (uint32_t)COUNT(Connectors)); ++i) {
        uint32_t Encoders[32];
        drm_mode_modeinfo Cached{};
        drm_mode_get_connector Connector{};
        Connector.connector_id = Connectors[i];
        Connector.count_modes = Probe ? 0 : 1;
        Connector.modes_ptr = (uint64_t)(uintptr_t)&Cached;
        if (ioctl(Kms->Fd, DRM_IOCTL_MODE_GETCONNECTOR, &Connector) != 0 || Connector.connection != 1)
            continue;

        uint32_t ModesRoom = Connector.count_modes;
        uint8_t* Mark = Scratch->At;
        uint8_t* Begin = ALIGN_UP(Mark, alignof(drm_mode_modeinfo));
        if (Begin > Scratch->End || ModesRoom > (uint64_t)(Scratch->End - Begin) / sizeof(drm_mode_modeinfo))
            continue;

        drm_mode_modeinfo* Modes = ModesRoom ? PUSH_ALLOC(Scratch, drm_mode_modeinfo, ModesRoom) : nullptr;
        Connector.count_props = 0;
        Connector.count_encoders = MIN(Connector.count_encoders, (uint32_t)COUNT(Encoders));
        Connector.modes_ptr = (uint64_t)(uintptr_t)Modes;
        Connector.encoders_ptr = (uint64_t)(uintptr_t)Encoders;
        if (ioctl(Kms->Fd, DRM_IOCTL_MODE_GETCONNECTOR, &Connector) != 0) {
            Scratch->At = Mark;
            continue;
        }

        if (Connector.count_modes > ModesRoom) {
            Scratch->At = Mark;
            LOG("nyla-wm kms: connector %u has %u modes, more than %u; skipped", Connector.connector_id,
                Connector.count_modes, ModesRoom);
            continue;
        }

        display_connector* Candidate = &Candidates[(*Count)++];
        *Candidate = display_connector{};
        Candidate->Id = Connector.connector_id;
        Candidate->MmWidth = Connector.mm_width;
        Candidate->MmHeight = Connector.mm_height;
        Candidate->Subpixel = Connector.subpixel;
        Candidate->Internal = Connector.connector_type == DRM_MODE_CONNECTOR_eDP || Connector.connector_type == DRM_MODE_CONNECTOR_LVDS || Connector.connector_type == DRM_MODE_CONNECTOR_DSI;
        Candidate->ModesCount = Connector.count_modes;
        Candidate->Modes = Modes;
        for (uint32_t j = 0; j < MIN(Connector.count_encoders, (uint32_t)COUNT(Encoders)); ++j) {
            drm_mode_get_encoder Encoder{};
            Encoder.encoder_id = Encoders[j];
            if (ioctl(Kms->Fd, DRM_IOCTL_MODE_GETENCODER, &Encoder) != 0)
                continue;

            Candidate->Crtcs |= Encoder.possible_crtcs;
            for (uint32_t k = 0; k < Kms->CrtcsCount; ++k) {
                if (Kms->Crtcs[k] == Encoder.crtc_id)
                    Candidate->CurrentCrtc = k;
            }
        }

        Candidate->Crtcs &= Kms->CrtcsCount == 32 ? UINT32_MAX : (1u << Kms->CrtcsCount) - 1;
        uint32_t Fields[] = {Candidate->Id, Candidate->Crtcs, Candidate->MmWidth, Candidate->MmHeight,
                             Candidate->Subpixel, Candidate->Internal, Candidate->ModesCount};
        *Topology = KmsHashBytes(*Topology, (uint8_t*)Fields, sizeof(Fields));
        *Topology = KmsHashBytes(*Topology, (uint8_t*)Modes, Candidate->ModesCount * sizeof(*Modes));
    }

    return true;
}

static bool
KmsSelectScreen(alloc* Scratch, display_plan* Plan)
{
    uint8_t* Mark = Scratch->At;
    display_connector Candidates[KMS_CONNECTORS];
    uint32_t Count;
    uint64_t Topology;
    if (!KmsReadConnectors(Scratch, Candidates, &Count, &Topology, !Kms->TopologyKnown))
        return false;

    bool Changed = !Kms->TopologyKnown || Kms->Topology != Topology;
    if (Changed && Kms->TopologyKnown) {
        Scratch->At = Mark;
        if (!KmsReadConnectors(Scratch, Candidates, &Count, &Topology, true))
            return false;
    }

    Changed = !Kms->TopologyKnown || Kms->Topology != Topology;
    bool Toggle = Kms->ToggleMirror;
    Kms->ToggleMirror = false;
    if (!Changed && !Toggle && Kms->Connected) {
        Scratch->At = Mark;
        return false;
    }

    bool Mirror = Changed ? false : Kms->Mirror;
    if (Toggle)
        Mirror = !Mirror;

    bool Selected = DisplayPlan(Candidates, Count, Mirror, Plan);
    if (!Selected && Mirror) {
        LOG("nyla-wm kms: no compatible mirror configuration");
        if (!Changed) {
            Scratch->At = Mark;
            return false;
        }

        Mirror = false;
        Selected = DisplayPlan(Candidates, Count, false, Plan);
    }

    Scratch->At = Mark;

    Kms->Topology = Topology;
    Kms->TopologyKnown = true;
    Kms->Connected = Selected;
    if (!Selected)
        return false;

    Kms->Mirror = Mirror;

    return true;
}

static bool
KmsProperty(uint32_t Object, uint32_t Type, const char* Name, uint64_t* Value)
{
    uint32_t Ids[64];
    uint64_t Values[COUNT(Ids)];

    drm_mode_obj_get_properties Properties{};
    Properties.obj_id = Object;
    Properties.obj_type = Type;
    if (ioctl(Kms->Fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &Properties) != 0)
        return false;

    Properties.count_props = MIN(Properties.count_props, (uint32_t)COUNT(Ids));
    Properties.props_ptr = (uint64_t)(uintptr_t)Ids;
    Properties.prop_values_ptr = (uint64_t)(uintptr_t)Values;
    if (ioctl(Kms->Fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &Properties) != 0)
        return false;

    for (uint32_t i = 0; i < Properties.count_props; ++i) {
        drm_mode_get_property Property{};
        Property.prop_id = Ids[i];
        if (ioctl(Kms->Fd, DRM_IOCTL_MODE_GETPROPERTY, &Property) != 0 || strcmp(Property.name, Name) != 0)
            continue;

        *Value = Values[i];
        return true;
    }

    return false;
}

static void
KmsReadModifiers(alloc* Scratch, uint32_t BlobId)
{
    drm_mode_get_blob Blob{};
    Blob.blob_id = BlobId;
    if (ioctl(Kms->Fd, DRM_IOCTL_MODE_GETPROPBLOB, &Blob) != 0 || Blob.length < sizeof(drm_format_modifier_blob))
        return;

    uint8_t* Mark = Scratch->At;
    uint8_t* Data = PUSH_ALLOC(Scratch, uint8_t, Blob.length);
    Blob.data = (uint64_t)(uintptr_t)Data;
    if (ioctl(Kms->Fd, DRM_IOCTL_MODE_GETPROPBLOB, &Blob) != 0) {
        Scratch->At = Mark;
        return;
    }

    drm_format_modifier_blob* Header = (drm_format_modifier_blob*)Data;
    ASSERT_ALWAYS(Header->formats_offset + (uint64_t)Header->count_formats * sizeof(uint32_t) <= Blob.length &&
                  Header->modifiers_offset + (uint64_t)Header->count_modifiers * sizeof(drm_format_modifier) <=
                      Blob.length);

    uint32_t* Formats = (uint32_t*)(Data + Header->formats_offset);
    drm_format_modifier* Modifiers = (drm_format_modifier*)(Data + Header->modifiers_offset);
    uint32_t Format = UINT32_MAX;

    for (uint32_t i = 0; i < Header->count_formats; ++i) {
        if (Formats[i] == KMS_FORMAT)
            Format = i;
    }

    for (uint32_t i = 0; i < Header->count_modifiers && Format != UINT32_MAX; ++i) {
        drm_format_modifier* Modifier = &Modifiers[i];
        if (Format < Modifier->offset || Format >= Modifier->offset + 64)
            continue;

        if (((Modifier->formats >> (Format - Modifier->offset)) & 1) && Kms->ModifiersCount < COUNT(Kms->Modifiers))
            Kms->Modifiers[Kms->ModifiersCount++] = Modifier->modifier;
    }

    Scratch->At = Mark;
}

static void
KmsFindPlaneModifiers(alloc* Scratch)
{
    uint32_t Planes[32];

    drm_mode_get_plane_res Resources{};
    ASSERT_ALWAYS(ioctl(Kms->Fd, DRM_IOCTL_MODE_GETPLANERESOURCES, &Resources) == 0);
    Resources.count_planes = MIN(Resources.count_planes, (uint32_t)COUNT(Planes));
    Resources.plane_id_ptr = (uint64_t)(uintptr_t)Planes;
    ASSERT_ALWAYS(ioctl(Kms->Fd, DRM_IOCTL_MODE_GETPLANERESOURCES, &Resources) == 0);

    for (uint32_t i = 0; i < Resources.count_planes; ++i) {
        drm_mode_get_plane Plane{};
        Plane.plane_id = Planes[i];
        if (ioctl(Kms->Fd, DRM_IOCTL_MODE_GETPLANE, &Plane) != 0 || !(Plane.possible_crtcs & (1u << Kms->CrtcIndex)))
            continue;

        uint64_t Type = 0;
        uint64_t Blob = 0;
        if (!KmsProperty(Planes[i], DRM_MODE_OBJECT_PLANE, "type", &Type) || Type != KMS_PLANE_PRIMARY)
            continue;

        if (KmsProperty(Planes[i], DRM_MODE_OBJECT_PLANE, "IN_FORMATS", &Blob))
            KmsReadModifiers(Scratch, (uint32_t)Blob);

        break;
    }

    if (!Kms->ModifiersCount)
        Kms->Modifiers[Kms->ModifiersCount++] = DRM_FORMAT_MOD_LINEAR;

    LOG("nyla-wm kms: %u scanout modifiers", Kms->ModifiersCount);
}

static bool
KmsFindModifiers(alloc* Scratch)
{
    uint64_t Common[COUNT(Kms->Modifiers)];
    uint32_t Count = 0;
    for (uint32_t i = 0; i < Kms->Plan.Count; ++i) {
        Kms->CrtcIndex = Kms->Plan.Assignments[i].CrtcIndex;
        Kms->ModifiersCount = 0;
        KmsFindPlaneModifiers(Scratch);
        if (!i) {
            Count = Kms->ModifiersCount;
            memcpy(Common, Kms->Modifiers, Count * sizeof(uint64_t));
            continue;
        }

        uint32_t Kept = 0;
        for (uint32_t j = 0; j < Count; ++j) {
            for (uint32_t k = 0; k < Kms->ModifiersCount; ++k) {
                if (Common[j] == Kms->Modifiers[k]) {
                    Common[Kept++] = Common[j];
                    break;
                }
            }
        }

        Count = Kept;
    }

    Kms->CrtcIndex = Kms->Plan.Assignments[0].CrtcIndex;
    if (!Count)
        return false;
    Kms->ModifiersCount = Count;
    memcpy(Kms->Modifiers, Common, Count * sizeof(uint64_t));

    return true;
}

static bool
KmsRefreshScreen(screen_info* Screen)
{
    if (!Kms || !Kms->Active)
        return false;

    display_plan Plan{};
    if (Kms->FlipPending && GetMonoTimeMillis() - Kms->FlipStarted < 500)
        return false;

    if (Kms->FlipPending) {
        ++Kms->Generation;
        Kms->FlipPending = false;
        Kms->Modeset = true;
    }

    if (!KmsSelectScreen(&Wm->Scratch, &Plan))
        return false;

    display_plan Previous = Kms->Plan;
    uint64_t PreviousModifiers[COUNT(Kms->Modifiers)];
    uint32_t PreviousCount = Kms->ModifiersCount;
    memcpy(PreviousModifiers, Kms->Modifiers, PreviousCount * sizeof(uint64_t));
    Kms->Plan = Plan;
    if (!KmsFindModifiers(&Wm->Scratch)) {
        Kms->Plan = Previous;
        Kms->Mirror = Previous.Count > 1;
        Kms->CrtcIndex = Previous.Assignments[0].CrtcIndex;
        Kms->ModifiersCount = PreviousCount;
        memcpy(Kms->Modifiers, PreviousModifiers, PreviousCount * sizeof(uint64_t));
        LOG("nyla-wm kms: selected displays have no common scanout modifier");
        return false;
    }

    ++Kms->Generation;
    Kms->Connector = Plan.Assignments[0].Connector;
    Kms->CrtcIndex = Plan.Assignments[0].CrtcIndex;
    Kms->Crtc = Kms->Crtcs[Kms->CrtcIndex];
    Kms->Mode = Plan.Assignments[0].Mode;
    *Screen = Plan.Screen;

    return true;
}

static void
KmsInitCursor()
{
    drm_get_cap Width{DRM_CAP_CURSOR_WIDTH, 0};
    drm_get_cap Height{DRM_CAP_CURSOR_HEIGHT, 0};
    if (ioctl(Kms->Fd, DRM_IOCTL_GET_CAP, &Width) != 0 || !Width.value)
        Width.value = 64;

    if (ioctl(Kms->Fd, DRM_IOCTL_GET_CAP, &Height) != 0 || !Height.value)
        Height.value = 64;

    uint32_t CursorWidth = (uint32_t)MIN(Width.value, (uint64_t)KMS_CURSOR_MAX);
    uint32_t CursorHeight = (uint32_t)MIN(Height.value, (uint64_t)KMS_CURSOR_MAX);

    for (uint32_t i = 0; i < KMS_CURSOR_BUFFERS; ++i) {
        drm_mode_create_dumb Dumb{};
        Dumb.width = CursorWidth;
        Dumb.height = CursorHeight;
        Dumb.bpp = 32;
        if (ioctl(Kms->Fd, DRM_IOCTL_MODE_CREATE_DUMB, &Dumb) != 0 || Dumb.pitch != CursorWidth * 4) {
            LOG("nyla-wm kms: no %ux%u cursor buffer, drawing the cursor", CursorWidth, CursorHeight);
            return;
        }

        drm_mode_map_dumb Map{};
        Map.handle = Dumb.handle;
        if (ioctl(Kms->Fd, DRM_IOCTL_MODE_MAP_DUMB, &Map) != 0) {
            LOG("nyla-wm kms: cannot map cursor buffer, drawing the cursor");
            return;
        }

        void* Pixels = mmap(nullptr, Dumb.size, PROT_READ | PROT_WRITE, MAP_SHARED, Kms->Fd, (off_t)Map.offset);
        if (Pixels == MAP_FAILED) {
            LOG("nyla-wm kms: cannot map cursor buffer, drawing the cursor");
            return;
        }

        memset(Pixels, 0, Dumb.size);
        Kms->CursorHandles[i] = Dumb.handle;
        Kms->CursorPixels[i] = (uint32_t*)Pixels;
    }

    Kms->CursorWidth = CursorWidth;
    Kms->CursorHeight = CursorHeight;
    Kms->CursorStale = true;
    LOG("nyla-wm kms: %ux%u cursor plane", CursorWidth, CursorHeight);
}

static void
KmsInit(alloc* Scratch, screen_info* Screen)
{
    uint32_t Major = 0;
    uint32_t Minor = 0;
    ASSERT_ALWAYS(RhiGetDrmDevice(&Major, &Minor), "rendering GPU has no display node");
    ASSERT_ALWAYS(RhiGetCapabilities().Flags & Capability_ExportTexture, "rendering GPU cannot export dma-bufs");

    KmsInitTty();

    Kms->Fd = KmsOpenCard(Major, Minor);
    ASSERT_ALWAYS(Kms->Fd >= 0, "no /dev/dri card for device %u:%u", Major, Minor);
    ASSERT_ALWAYS(ioctl(Kms->Fd, DRM_IOCTL_SET_MASTER, 0) == 0, "cannot become DRM master: %s", strerror(errno));

    Kms->Device = gbm_create_device(Kms->Fd);
    ASSERT_ALWAYS(Kms->Device, "cannot create scanout allocator: %s", strerror(errno));
    LOG("nyla-wm kms: scanout allocator %s", gbm_device_get_backend_name(Kms->Device));

    drm_set_client_cap Planes{DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1};
    ASSERT_ALWAYS(ioctl(Kms->Fd, DRM_IOCTL_SET_CLIENT_CAP, &Planes) == 0);

    ASSERT_ALWAYS(KmsSelectScreen(Scratch, &Kms->Plan), "no connected screen on the rendering GPU");
    Kms->Connector = Kms->Plan.Assignments[0].Connector;
    Kms->CrtcIndex = Kms->Plan.Assignments[0].CrtcIndex;
    Kms->Crtc = Kms->Crtcs[Kms->CrtcIndex];
    Kms->Mode = Kms->Plan.Assignments[0].Mode;
    ASSERT_ALWAYS(KmsFindModifiers(Scratch), "selected displays have no common scanout modifier");
    KmsInitCursor();

    Kms->Modeset = true;
    *Screen = Kms->Plan.Screen;
}

static void
KmsCreateOutputs(rhi_texture* Textures, rhi_render_target_view* Views, rhi_texture_format Format)
{
    rhi_texture_usage Usage = (rhi_texture_usage)(TextureUsage_ColorTarget | TextureUsage_TransferSrc);

    uint64_t ImportModifiers[COUNT(Kms->Modifiers)];
    uint32_t ImportCount = RhiGetImportModifiers(Format, Usage, ImportModifiers, COUNT(ImportModifiers));
    uint64_t Modifiers[COUNT(Kms->Modifiers)];
    uint32_t Count = 0;
    for (uint32_t i = 0; i < Kms->ModifiersCount; ++i) {
        for (uint32_t j = 0; j < ImportCount; ++j) {
            if (Kms->Modifiers[i] == ImportModifiers[j]) {
                Modifiers[Count++] = Kms->Modifiers[i];
                break;
            }
        }
    }

    ASSERT_ALWAYS(Count, "no scanout modifier the GPU can import for rendering");

    for (uint32_t i = 0; i < KMS_BUFFERS; ++i) {
        gbm_bo* Buffer = gbm_bo_create_with_modifiers2(Kms->Device, Wm->Screen.Width, Wm->Screen.Height,
                                                       KMS_FORMAT, Modifiers, Count,
                                                       GBM_BO_USE_SCANOUT | GBM_BO_USE_RENDERING);
        ASSERT_ALWAYS(Buffer, "cannot allocate scanout buffer: %s", strerror(errno));
        Kms->Buffers[i] = Buffer;

        rhi_shared_texture Import{};
        Import.Fd = gbm_bo_get_fd(Buffer);
        ASSERT_ALWAYS(Import.Fd >= 0, "cannot export scanout buffer: %s", strerror(errno));
        Import.Modifier = gbm_bo_get_modifier(Buffer);
        Import.Pitch = gbm_bo_get_stride_for_plane(Buffer, 0);
        Import.Offset = gbm_bo_get_offset(Buffer, 0);
        Textures[i] = RhiImportTexture("Scanout", Wm->Screen.Width, Wm->Screen.Height, Usage, Format, &Import);
        close(Import.Fd);
        ASSERT_ALWAYS(Textures[i], "cannot import scanout buffer for rendering");
        Views[i] = RhiCreateRenderTargetView("Scanout", Textures[i], TextureFormatNone);

        drm_mode_fb_cmd2 Framebuffer{};
        Framebuffer.width = Wm->Screen.Width;
        Framebuffer.height = Wm->Screen.Height;
        Framebuffer.pixel_format = KMS_FORMAT;
        Framebuffer.flags = DRM_MODE_FB_MODIFIERS;
        Framebuffer.handles[0] = gbm_bo_get_handle_for_plane(Buffer, 0).u32;
        Framebuffer.pitches[0] = Import.Pitch;
        Framebuffer.offsets[0] = Import.Offset;
        Framebuffer.modifier[0] = Import.Modifier;
        ASSERT_ALWAYS(ioctl(Kms->Fd, DRM_IOCTL_MODE_ADDFB2, &Framebuffer) == 0, "ADDFB2 failed: %s", strerror(errno));
        Kms->Framebuffers[i] = Framebuffer.fb_id;

        LOG("nyla-wm kms: scanout %u fb %u size %ux%u logical %ux%u modifier 0x%llx pitch %u offset %u", i,
            Framebuffer.fb_id, Wm->Screen.Width, Wm->Screen.Height, Wm->LogicalWidth, Wm->LogicalHeight,
            (unsigned long long)Import.Modifier, Import.Pitch, Import.Offset);
    }
}

static uint64_t
PresentClockNs()
{
    timespec Now{};
    clock_gettime(CLOCK_MONOTONIC, &Now);

    return (uint64_t)Now.tv_sec * 1000000000ull + (uint64_t)Now.tv_nsec;
}

static uint64_t
KmsRefreshNs()
{
    uint32_t Refresh = DisplayRefresh(&Kms->Mode);

    return Refresh ? 1000000000000ull / Refresh : 0;
}

static bool
KmsReady()
{
    return Kms->Active && Kms->Connected && !Kms->FlipPending;
}

static bool
CursorHeld()
{
    return Wm->CursorScheduled && Kms->FlipPending;
}

static void
KmsSetScanout(uint32_t Shown, uint32_t Pending)
{
    if (Shown == Wm->ScanoutShown && Pending == Wm->ScanoutPending)
        return;

    Wm->ScanoutShown = Shown;
    Wm->ScanoutPending = Pending;
    ReleaseRetiredBackbuffers();
}

static uint32_t
KmsCreateClientFramebuffer(backbuffer_pool* Info)
{
    DASSERT(Info->Format == DRM_FORMAT_XRGB8888 || Info->Format == DRM_FORMAT_ARGB8888);

    bool Supported = Info->Modifier == DRM_FORMAT_MOD_INVALID;
    for (uint32_t i = 0; i < Kms->ModifiersCount && !Supported; ++i)
        Supported = Kms->Modifiers[i] == Info->Modifier;

    if (!Supported) {
        LOG("nyla-wm kms: client buffer %ux%u modifier 0x%" PRIx64 " is not scanout capable on every display",
            Info->Width, Info->Height, Info->Modifier);
        return 0;
    }

    drm_prime_handle Prime{};
    Prime.fd = Info->Fd;
    if (ioctl(Kms->Fd, DRM_IOCTL_PRIME_FD_TO_HANDLE, &Prime) != 0) {
        LOG("nyla-wm kms: cannot import client dmabuf for scanout: %s", strerror(errno));
        return 0;
    }

    drm_mode_fb_cmd2 Fb{};
    Fb.width = Info->Width;
    Fb.height = Info->Height;
    Fb.pixel_format = KMS_FORMAT;
    Fb.handles[0] = Prime.handle;
    Fb.pitches[0] = Info->Stride;
    Fb.offsets[0] = Info->Offset;
    if (Info->Modifier != DRM_FORMAT_MOD_INVALID) {
        Fb.flags = DRM_MODE_FB_MODIFIERS;
        Fb.modifier[0] = Info->Modifier;
    }

    bool Added = ioctl(Kms->Fd, DRM_IOCTL_MODE_ADDFB2, &Fb) == 0;
    if (!Added) {
        LOG("nyla-wm kms: client buffer %ux%u modifier 0x%" PRIx64 " cannot be scanned out: %s", Info->Width,
            Info->Height, Info->Modifier, strerror(errno));
    }

    drm_gem_close Close{};
    Close.handle = Prime.handle;
    ioctl(Kms->Fd, DRM_IOCTL_GEM_CLOSE, &Close);

    return Added ? Fb.fb_id : 0;
}

static void
KmsCloseClientFramebuffer(uint32_t Fb, uint32_t Pool)
{
    drm_mode_closefb Close{};
    Close.fb_id = Fb;
    if (ioctl(Kms->Fd, DRM_IOCTL_MODE_CLOSEFB, &Close) == 0)
        return;

    ioctl(Kms->Fd, DRM_IOCTL_MODE_RMFB, &Fb);
    if (Pool == Wm->ScanoutShown || Pool == Wm->ScanoutPending) {
        Kms->Modeset = true;
        Wm->RenderDirty = true;
    }
}

static bool
KmsPresent(uint32_t Fb, uint32_t Scanout)
{
    if (Kms->Modeset) {
        DASSERT(!Scanout);
        for (uint32_t i = 0; i < Kms->CrtcsCount; ++i) {
            bool Used = false;
            for (uint32_t j = 0; j < Kms->Plan.Count; ++j)
                Used = Used || Kms->Plan.Assignments[j].CrtcIndex == i;

            if (!Used) {
                drm_mode_crtc Disabled{};
                Disabled.crtc_id = Kms->Crtcs[i];
                ioctl(Kms->Fd, DRM_IOCTL_MODE_SETCRTC, &Disabled);
            }
        }

        for (uint32_t i = 0; i < Kms->Plan.Count; ++i) {
            display_assignment* Assignment = &Kms->Plan.Assignments[i];
            drm_mode_crtc Crtc{};
            Crtc.set_connectors_ptr = (uint64_t)(uintptr_t)&Assignment->Connector;
            Crtc.count_connectors = 1;
            Crtc.crtc_id = Kms->Crtcs[Assignment->CrtcIndex];
            Crtc.fb_id = Fb;
            Crtc.mode_valid = 1;
            Crtc.mode = Assignment->Mode;
            if (ioctl(Kms->Fd, DRM_IOCTL_MODE_SETCRTC, &Crtc) != 0) {
                LOG("nyla-wm kms: connector %u SETCRTC failed: %s", Assignment->Connector, strerror(errno));
                Kms->Connected = false;
                Kms->TopologyKnown = false;
                return false;
            }

            drm_mode_crtc Active{};
            Active.crtc_id = Crtc.crtc_id;
            if (ioctl(Kms->Fd, DRM_IOCTL_MODE_GETCRTC, &Active) == 0) {
                LOG("nyla-wm kms: connector %u crtc %u active %ux%u at %u,%u fb %u requested %ux%u fb %u",
                    Assignment->Connector, Active.crtc_id, Active.mode.hdisplay, Active.mode.vdisplay, Active.x,
                    Active.y, Active.fb_id, Assignment->Mode.hdisplay, Assignment->Mode.vdisplay, Crtc.fb_id);
            }
        }

        Kms->Modeset = false;
        Kms->VblankNs = 0;
        MetricsAdd(&WmMetrics.Metrics, WmMetrics.Modesets, 1);
        Kms->CursorStale = true;
        KmsSetScanout(0, 0);
        RhiReportVsync(0, KmsRefreshNs(), RhiGetTiming().Submitted);
        return true;
    }

    timespec Mono{};
    clock_gettime(CLOCK_MONOTONIC, &Mono);
    Kms->QueuedNs = (uint64_t)Mono.tv_sec * 1000000000ull + (uint64_t)Mono.tv_nsec;

    Kms->PendingFlips = 0;
    Kms->FlipStarted = GetMonoTimeMillis();
    Kms->FlipFrame = RhiGetTiming().Submitted;
    KmsSetScanout(Wm->ScanoutShown, Scanout);
    for (uint32_t i = 0; i < Kms->Plan.Count; ++i) {
        drm_mode_crtc_page_flip Flip{};
        Flip.crtc_id = Kms->Crtcs[Kms->Plan.Assignments[i].CrtcIndex];
        Flip.fb_id = Fb;
        Flip.flags = DRM_MODE_PAGE_FLIP_EVENT;
        Flip.user_data = Kms->Generation;
        if (ioctl(Kms->Fd, DRM_IOCTL_MODE_PAGE_FLIP, &Flip) != 0) {
            LOG("nyla-wm kms: page flip failed: %s", strerror(errno));
            if (!Scanout)
                Kms->Modeset = true;
        } else {
            ++Kms->PendingFlips;
        }
    }

    Kms->FlipPending = Kms->PendingFlips != 0;
    if (!Kms->FlipPending)
        KmsSetScanout(Wm->ScanoutShown, 0);

    return Kms->PendingFlips == Kms->Plan.Count;
}

static bool
KmsCursor(uint32_t Flags, uint32_t Handle, int32_t X, int32_t Y, int32_t HotspotX, int32_t HotspotY)
{
    for (uint32_t i = 0; i < Kms->Plan.Count; ++i) {
        drm_mode_cursor2 Cursor{};
        Cursor.flags = Flags;
        Cursor.crtc_id = Kms->Crtcs[Kms->Plan.Assignments[i].CrtcIndex];
        Cursor.x = X;
        Cursor.y = Y;
        Cursor.width = Kms->CursorWidth;
        Cursor.height = Kms->CursorHeight;
        Cursor.handle = Handle;
        Cursor.hot_x = HotspotX;
        Cursor.hot_y = HotspotY;
        if (ioctl(Kms->Fd, DRM_IOCTL_MODE_CURSOR2, &Cursor) == 0)
            continue;

        if (errno == EACCES || errno == EPERM || errno == EINTR || errno == EBUSY) {
            Kms->CursorStale = true;
            return false;
        }

        LOG("nyla-wm kms: cursor plane failed: %s; drawing the cursor", strerror(errno));
        Kms->CursorFailed = true;
        return false;
    }

    return true;
}

static uint64_t
KmsVblankLeadNs()
{
    drm_mode_modeinfo* Mode = &Kms->Mode;
    if (!Mode->clock || Mode->vtotal <= Mode->vdisplay)
        return 0;

    return (uint64_t)(Mode->vtotal - Mode->vdisplay) * Mode->htotal * 1000000ull / Mode->clock;
}

static uint64_t
KmsCursorDueNs(uint64_t Now)
{
    uint64_t Refresh = KmsRefreshNs();
    uint64_t Lead = KmsVblankLeadNs() + Wm->CursorCostNs + Refresh / 20;
    if (!Refresh || !Kms->VblankNs || Now > Kms->VblankNs + KMS_VBLANK_VALID_NS || Lead >= Refresh)
        return Now;

    uint64_t Vblank = Kms->VblankNs;
    if (Now + Lead > Vblank)
        Vblank += ((Now + Lead - Vblank) / Refresh + 1) * Refresh;

    return Vblank - Lead;
}

static void
KmsRequestVblank(uint64_t Now)
{
    if (Kms->VblankRequested || Kms->FlipPending || (Kms->VblankNs && Now < Kms->VblankNs + KMS_VBLANK_FRESH_NS))
        return;

    drm_wait_vblank Wait{};
    Wait.request.type = (drm_vblank_seq_type)(_DRM_VBLANK_RELATIVE | _DRM_VBLANK_EVENT |
                                              ((Kms->CrtcIndex << _DRM_VBLANK_HIGH_CRTC_SHIFT) & _DRM_VBLANK_HIGH_CRTC_MASK));
    Wait.request.sequence = 1;
    Wait.request.signal = (unsigned long)Kms->Generation;
    Kms->VblankRequested = ioctl(Kms->Fd, DRM_IOCTL_WAIT_VBLANK, &Wait) == 0;
}

static void
KmsReportVblank(uint32_t Crtc, uint64_t Ns)
{
    if (!Crtc || Crtc == Kms->Crtc)
        Kms->VblankNs = Ns;

    if (Kms->FlipPending)
        return;

    timespec Mono{};
    clock_gettime(CLOCK_MONOTONIC, &Mono);
    uint64_t MonoNs = (uint64_t)Mono.tv_sec * 1000000000ull + (uint64_t)Mono.tv_nsec;
    uint64_t AgoUs = MonoNs > Ns ? (MonoNs - Ns) / 1000 : 0;
    uint64_t Now = GetMonoTimeMicros();
    RhiReportVsync(Now > AgoUs ? Now - AgoUs : 0, KmsRefreshNs(), Kms->FlipFrame);
}

static uint64_t
KmsFlipShownNs(uint64_t StampNs)
{
    uint64_t Refresh = KmsRefreshNs();
    if (StampNs > Kms->QueuedNs || !Refresh)
        return StampNs;

    return StampNs + ((Kms->QueuedNs - StampNs) / Refresh + 1) * Refresh;
}

static void
KmsDispatch()
{
    uint8_t Buffer[1024];
    ssize_t Size = read(Kms->Fd, Buffer, sizeof(Buffer));

    for (ssize_t At = 0; At + (ssize_t)sizeof(drm_event) <= Size;) {
        drm_event* Event = (drm_event*)(Buffer + At);
        if (Event->length < sizeof(drm_event) || At + Event->length > Size)
            break;

        if (Event->type == DRM_EVENT_FLIP_COMPLETE && Event->length >= sizeof(drm_event_vblank)) {
            drm_event_vblank* Vblank = (drm_event_vblank*)Event;
            if (Vblank->user_data == Kms->Generation) {
                if (Kms->PendingFlips)
                    --Kms->PendingFlips;

                uint64_t StampNs = (uint64_t)Vblank->tv_sec * 1000000000ull + (uint64_t)Vblank->tv_usec * 1000ull;
                uint64_t FlipNs = KmsFlipShownNs(StampNs);
                Kms->FlipPending = Kms->PendingFlips != 0;
                if (!Kms->FlipPending) {
                    Wm->CursorScheduled = false;
                    KmsSetScanout(Wm->ScanoutPending, 0);

                    metrics* Metrics = &WmMetrics.Metrics;
                    uint64_t Previous = WmMetrics.FlippedNs;
                    if (FlipNs > Kms->QueuedNs)
                        MetricsEvent(Metrics, WmMetrics.FlipLatency, (int64_t)(FlipNs - Kms->QueuedNs));

                    if (Previous && FlipNs > Previous && FlipNs - Previous < KmsRefreshNs() * 4)
                        MetricsEvent(Metrics, WmMetrics.FlipInterval, (int64_t)(FlipNs - Previous));

                    MetricsSet(Metrics, WmMetrics.FlipIntervalRef, (int64_t)KmsRefreshNs());

                    WmMetrics.FlippedNs = FlipNs;
                }

                Kms->LastFlipNs = FlipNs;
                KmsReportVblank(Vblank->crtc_id, StampNs);
            }
        }

        if (Event->type == DRM_EVENT_VBLANK && Event->length >= sizeof(drm_event_vblank)) {
            drm_event_vblank* Vblank = (drm_event_vblank*)Event;
            Kms->VblankRequested = false;
            if (Vblank->user_data == Kms->Generation)
                KmsReportVblank(Vblank->crtc_id, (uint64_t)Vblank->tv_sec * 1000000000ull + (uint64_t)Vblank->tv_usec * 1000ull);
        }

        At += Event->length;
    }
}

static void
KmsAcquire(uint64_t Now)
{
    if (!Kms || !Kms->AcquireAt || Kms->AcquireAt > Now)
        return;

    if (ioctl(Kms->Fd, DRM_IOCTL_SET_MASTER, 0) != 0) {
        Kms->AcquireAt = Now + KMS_ACQUIRE_RETRY_MS;
        return;
    }

    ++Kms->Generation;
    Kms->AcquireAt = 0;
    Kms->Active = true;
    Kms->Modeset = true;
    Kms->FlipPending = false;
    Kms->VblankRequested = false;
    Kms->CursorStale = true;
    Wm->RenderDirty = true;
    LOG("nyla-wm kms: acquired display");
}

static void
KmsHandleSignals()
{
    signalfd_siginfo Info;

    while (read(Kms->Signals, &Info, sizeof(Info)) == sizeof(Info)) {
        if (Info.ssi_signo == KMS_RELEASE_SIGNAL) {
            ioctl(Kms->Fd, DRM_IOCTL_DROP_MASTER, 0);
            ioctl(Kms->Tty, VT_RELDISP, 1);
            Kms->Active = false;
            Kms->AcquireAt = 0;
            InputSetSuspended(true);
            LOG("nyla-wm kms: released VT");
        } else if (Info.ssi_signo == KMS_ACQUIRE_SIGNAL) {
            ioctl(Kms->Tty, VT_RELDISP, VT_ACKACQ);
            Kms->AcquireAt = GetMonoTimeMillis();
            InputSetSuspended(false);
            LOG("nyla-wm kms: acquired VT");
        }
    }
}

static void
KmsReleaseOutputs()
{
    RhiWaitCmdList(rhi->GraphicsQueue.Cmd);
    for (uint32_t i = 0; i < KMS_BUFFERS; ++i) {
        ioctl(Kms->Fd, DRM_IOCTL_MODE_RMFB, &Kms->Framebuffers[i]);
        RhiDestroyRenderTargetView(Wm->OutputViews[i]);
        RhiDestroyTexture(Wm->Outputs[i]);
        gbm_bo_destroy(Kms->Buffers[i]);
    }
}
