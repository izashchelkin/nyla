static void
DisplayAddSignals(sigset_t* Signals)
{
    sigaddset(Signals, SIGTERM);
    sigaddset(Signals, SIGINT);
    sigaddset(Signals, SIGHUP);
    sigaddset(Signals, SIGQUIT);
}

static void
DisplayOpenMetrics()
{
    MetricsOpen(&App->Metrics.Handle, "nyla-wm");
}

static bool
RunAndWait(const char** Argv)
{
    pid_t Pid = SpawnProcess(Argv, false);
    if (Pid < 0)
        return false;

    int Status = 0;
    return waitpid(Pid, &Status, 0) == Pid && WIFEXITED(Status) && WEXITSTATUS(Status) == 0;
}

static void
StopDesktopPortals()
{
    const char* Stop[] = {"systemctl", "--user", "stop", "xdg-desktop-portal.service",
                          "xdg-desktop-portal-wlr.service", "xdg-desktop-portal-gtk.service", nullptr};
    if (!RunAndWait(Stop))
        fprintf(stderr, "nyla-wm: cannot stop desktop portals\n");
}

static void
DisplayPublishSession()
{
    const char* Update[] = {"dbus-update-activation-environment", "--systemd", "WAYLAND_DISPLAY",
                            "XDG_SESSION_TYPE", "XDG_CURRENT_DESKTOP", "XDG_SESSION_DESKTOP", nullptr};
    if (!RunAndWait(Update)) {
        fprintf(stderr, "nyla-wm: cannot publish the Wayland session\n");
        return;
    }

    StopDesktopPortals();
    atexit(StopDesktopPortals);
}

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

    if (Best && !Width)
        return DisplayMode(Connector, Best->hdisplay, Best->vdisplay);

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
DisplayRestoreTty()
{
    vt_mode Mode{};
    Mode.mode = VT_AUTO;
    ioctl(App->Kms.Tty, VT_SETMODE, &Mode);
    ioctl(App->Kms.Tty, KDSKBMODE, App->Kms.KeyboardMode);
    ioctl(App->Kms.Tty, KDSETMODE, KD_TEXT);
    tcflush(App->Kms.Tty, TCIFLUSH);
}

static void
OnFatalSignal(int Signal)
{
    DisplayRestoreTty();
    signal(Signal, SIG_DFL);
    raise(Signal);
}

static void
DisplayPrepare()
{
    App->Kms.Fd = -1;
    App->Kms.Tty = -1;
    App->Kms.KeyboardMode = K_UNICODE;

    sigset_t Set;
    sigemptyset(&Set);
    sigaddset(&Set, KMS_RELEASE_SIGNAL);
    sigaddset(&Set, KMS_ACQUIRE_SIGNAL);
    sigprocmask(SIG_BLOCK, &Set, nullptr);
    App->Kms.Signals = signalfd(-1, &Set, SFD_CLOEXEC | SFD_NONBLOCK);
    ASSERT_ALWAYS(App->Kms.Signals >= 0);

    App->Kms.HotplugFd = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_KOBJECT_UEVENT);
    sockaddr_nl Address{};
    Address.nl_family = AF_NETLINK;
    Address.nl_groups = 1;
    int Bound = bind(App->Kms.HotplugFd, (sockaddr*)&Address, sizeof(Address));
    ASSERT_ALWAYS(Bound == 0, "cannot listen for screen changes: %s", strerror(errno));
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
            pollfd Signals{App->SignalFd, POLLIN, 0};
            if (poll(&Signals, 1, 100) > 0)
                ReadSignals();

            ASSERT_ALWAYS(ioctl(STDIN_FILENO, VT_GETSTATE, &State) == 0);
        }

        InputSetSuspended(false);
    }

    App->Kms.Tty = STDIN_FILENO;

    int KeyboardMode = K_UNICODE;
    ioctl(App->Kms.Tty, KDGKBMODE, &KeyboardMode);
    App->Kms.KeyboardMode = KeyboardMode == K_OFF ? K_UNICODE : KeyboardMode;

    int Fatal[] = {SIGSEGV, SIGILL, SIGABRT, SIGFPE, SIGTRAP};

    for (uint32_t i = 0; i < COUNT(Fatal); ++i)
        signal(Fatal[i], OnFatalSignal);

    atexit(DisplayRestoreTty);

    vt_mode Mode{};
    Mode.mode = VT_PROCESS;
    Mode.relsig = KMS_RELEASE_SIGNAL;
    Mode.acqsig = KMS_ACQUIRE_SIGNAL;
    ASSERT_ALWAYS(ioctl(App->Kms.Tty, VT_SETMODE, &Mode) == 0, "VT_SETMODE failed: %s", strerror(errno));
    ASSERT_ALWAYS(ioctl(App->Kms.Tty, KDSETMODE, KD_GRAPHICS) == 0, "KDSETMODE failed: %s", strerror(errno));
    ASSERT_ALWAYS(ioctl(App->Kms.Tty, KDSKBMODE, K_OFF) == 0, "KDSKBMODE failed: %s", strerror(errno));
    tcflush(App->Kms.Tty, TCIFLUSH);

    App->Kms.Active = true;
}

static uint64_t
KmsHashBytes(uint64_t Hash, uint8_t* Bytes, size_t Size)
{
    for (size_t i = 0; i < Size; ++i)
        Hash = (Hash ^ Bytes[i]) * 1099511628211ull;

    return Hash;
}

static bool
KmsReadConnectors(alloc* Scratch, display_connector* Candidates, uint32_t* Count, uint64_t* Topology)
{
    uint32_t Connectors[KMS_CONNECTORS];
    drm_mode_card_res Resources{};
    if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_GETRESOURCES, &Resources) != 0)
        return false;

    Resources.count_fbs = 0;
    Resources.count_encoders = 0;
    Resources.count_connectors = MIN(Resources.count_connectors, (uint32_t)COUNT(Connectors));
    Resources.count_crtcs = MIN(Resources.count_crtcs, (uint32_t)COUNT(App->Kms.Crtcs));
    Resources.connector_id_ptr = (uint64_t)(uintptr_t)Connectors;
    Resources.crtc_id_ptr = (uint64_t)(uintptr_t)App->Kms.Crtcs;
    if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_GETRESOURCES, &Resources) != 0)
        return false;

    App->Kms.CrtcsCount = MIN(Resources.count_crtcs, (uint32_t)COUNT(App->Kms.Crtcs));
    *Count = 0;
    *Topology = 14695981039346656037ull;
    for (uint32_t i = 0; i < MIN(Resources.count_connectors, (uint32_t)COUNT(Connectors)); ++i) {
        uint32_t Encoders[32];
        drm_mode_get_connector Connector{};
        Connector.connector_id = Connectors[i];
        if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_GETCONNECTOR, &Connector) != 0 || Connector.connection != 1)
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
        if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_GETCONNECTOR, &Connector) != 0) {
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
            if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_GETENCODER, &Encoder) != 0)
                continue;

            Candidate->Crtcs |= Encoder.possible_crtcs;
            for (uint32_t k = 0; k < App->Kms.CrtcsCount; ++k) {
                if (App->Kms.Crtcs[k] == Encoder.crtc_id)
                    Candidate->CurrentCrtc = k;
            }
        }

        Candidate->Crtcs &= App->Kms.CrtcsCount == 32 ? UINT32_MAX : (1u << App->Kms.CrtcsCount) - 1;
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
    if (App->Kms.TopologyKnown && !App->Kms.Hotplug && !App->Kms.ToggleMirror)
        return false;

    uint8_t* Mark = Scratch->At;
    display_connector Candidates[KMS_CONNECTORS];
    uint32_t Count;
    uint64_t Topology;
    if (!KmsReadConnectors(Scratch, Candidates, &Count, &Topology)) {
        Scratch->At = Mark;
        return false;
    }

    App->Kms.Hotplug = false;
    bool Changed = !App->Kms.TopologyKnown || App->Kms.Topology != Topology;
    bool Toggle = App->Kms.ToggleMirror;
    App->Kms.ToggleMirror = false;
    if (!Changed && !Toggle && App->Kms.Connected) {
        Scratch->At = Mark;
        return false;
    }

    bool Mirror = Changed ? false : App->Kms.Mirror;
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

    App->Kms.Topology = Topology;
    App->Kms.TopologyKnown = true;
    App->Kms.Connected = Selected;
    if (!Selected)
        return false;

    App->Kms.Mirror = Mirror;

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
    if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &Properties) != 0)
        return false;

    Properties.count_props = MIN(Properties.count_props, (uint32_t)COUNT(Ids));
    Properties.props_ptr = (uint64_t)(uintptr_t)Ids;
    Properties.prop_values_ptr = (uint64_t)(uintptr_t)Values;
    if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &Properties) != 0)
        return false;

    for (uint32_t i = 0; i < Properties.count_props; ++i) {
        drm_mode_get_property Property{};
        Property.prop_id = Ids[i];
        if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_GETPROPERTY, &Property) != 0 || strcmp(Property.name, Name) != 0)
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
    if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_GETPROPBLOB, &Blob) != 0 || Blob.length < sizeof(drm_format_modifier_blob))
        return;

    uint8_t* Mark = Scratch->At;
    uint8_t* Data = PUSH_ALLOC(Scratch, uint8_t, Blob.length);
    Blob.data = (uint64_t)(uintptr_t)Data;
    if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_GETPROPBLOB, &Blob) != 0) {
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

        if (((Modifier->formats >> (Format - Modifier->offset)) & 1) && App->Kms.ModifiersCount < COUNT(App->Kms.Modifiers))
            App->Kms.Modifiers[App->Kms.ModifiersCount++] = Modifier->modifier;
    }

    Scratch->At = Mark;
}

static void
KmsFindPlaneModifiers(alloc* Scratch)
{
    uint32_t Planes[32];

    drm_mode_get_plane_res Resources{};
    ASSERT_ALWAYS(ioctl(App->Kms.Fd, DRM_IOCTL_MODE_GETPLANERESOURCES, &Resources) == 0);
    Resources.count_planes = MIN(Resources.count_planes, (uint32_t)COUNT(Planes));
    Resources.plane_id_ptr = (uint64_t)(uintptr_t)Planes;
    ASSERT_ALWAYS(ioctl(App->Kms.Fd, DRM_IOCTL_MODE_GETPLANERESOURCES, &Resources) == 0);

    for (uint32_t i = 0; i < Resources.count_planes; ++i) {
        drm_mode_get_plane Plane{};
        Plane.plane_id = Planes[i];
        if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_GETPLANE, &Plane) != 0 || !(Plane.possible_crtcs & (1u << App->Kms.CrtcIndex)))
            continue;

        uint64_t Type = 0;
        uint64_t Blob = 0;
        if (!KmsProperty(Planes[i], DRM_MODE_OBJECT_PLANE, "type", &Type) || Type != KMS_PLANE_PRIMARY)
            continue;

        if (KmsProperty(Planes[i], DRM_MODE_OBJECT_PLANE, "IN_FORMATS", &Blob))
            KmsReadModifiers(Scratch, (uint32_t)Blob);

        break;
    }

    if (!App->Kms.ModifiersCount)
        App->Kms.Modifiers[App->Kms.ModifiersCount++] = DRM_FORMAT_MOD_LINEAR;

    LOG("nyla-wm kms: %u scanout modifiers", App->Kms.ModifiersCount);
}

static bool
KmsFindModifiers(alloc* Scratch)
{
    uint64_t Common[COUNT(App->Kms.Modifiers)];
    uint32_t Count = 0;
    for (uint32_t i = 0; i < App->Kms.Plan.Count; ++i) {
        App->Kms.CrtcIndex = App->Kms.Plan.Assignments[i].CrtcIndex;
        App->Kms.ModifiersCount = 0;
        KmsFindPlaneModifiers(Scratch);
        if (!i) {
            Count = App->Kms.ModifiersCount;
            memcpy(Common, App->Kms.Modifiers, Count * sizeof(uint64_t));
            continue;
        }

        uint32_t Kept = 0;
        for (uint32_t j = 0; j < Count; ++j) {
            for (uint32_t k = 0; k < App->Kms.ModifiersCount; ++k) {
                if (Common[j] == App->Kms.Modifiers[k]) {
                    Common[Kept++] = Common[j];
                    break;
                }
            }
        }

        Count = Kept;
    }

    App->Kms.CrtcIndex = App->Kms.Plan.Assignments[0].CrtcIndex;
    if (!Count)
        return false;
    App->Kms.ModifiersCount = Count;
    memcpy(App->Kms.Modifiers, Common, Count * sizeof(uint64_t));

    return true;
}

static bool
DisplayRefreshScreen(screen_info* Screen)
{
    if (!App->Kms.Active)
        return false;

    display_plan Plan{};
    if (App->Kms.FlipPending && GetMonoTimeMillis() - App->Kms.FlipStarted < 500)
        return false;

    if (App->Kms.FlipPending) {
        ++App->Kms.Generation;
        App->Kms.FlipPending = false;
        App->Kms.Modeset = true;
    }

    if (!KmsSelectScreen(&App->Scratch, &Plan))
        return false;

    display_plan Previous = App->Kms.Plan;
    uint64_t PreviousModifiers[COUNT(App->Kms.Modifiers)];
    uint32_t PreviousCount = App->Kms.ModifiersCount;
    memcpy(PreviousModifiers, App->Kms.Modifiers, PreviousCount * sizeof(uint64_t));
    App->Kms.Plan = Plan;
    if (!KmsFindModifiers(&App->Scratch)) {
        App->Kms.Plan = Previous;
        App->Kms.Mirror = Previous.Count > 1;
        App->Kms.CrtcIndex = Previous.Assignments[0].CrtcIndex;
        App->Kms.ModifiersCount = PreviousCount;
        memcpy(App->Kms.Modifiers, PreviousModifiers, PreviousCount * sizeof(uint64_t));
        LOG("nyla-wm kms: selected displays have no common scanout modifier");
        return false;
    }

    ++App->Kms.Generation;
    App->Kms.Connector = Plan.Assignments[0].Connector;
    App->Kms.CrtcIndex = Plan.Assignments[0].CrtcIndex;
    App->Kms.Crtc = App->Kms.Crtcs[App->Kms.CrtcIndex];
    App->Kms.Mode = Plan.Assignments[0].Mode;
    App->Kms.Modeset = true;
    *Screen = Plan.Screen;
    LOG("nyla-wm kms: %s %ux%u scale %u%%", App->Kms.Mirror ? "mirror" : "single display", Screen->Width,
        Screen->Height, ScreenScale(Screen) * 100 / 120);

    return true;
}

static uint8_t*
KmsCreateDumb(uint32_t Width, uint32_t Height, drm_mode_create_dumb* Dumb)
{
    *Dumb = drm_mode_create_dumb{};
    Dumb->width = Width;
    Dumb->height = Height;
    Dumb->bpp = 32;
    if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_CREATE_DUMB, Dumb) != 0)
        return nullptr;

    drm_mode_map_dumb Map{};
    Map.handle = Dumb->handle;
    void* Pixels = MAP_FAILED;
    if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_MAP_DUMB, &Map) == 0)
        Pixels = mmap(nullptr, Dumb->size, PROT_READ | PROT_WRITE, MAP_SHARED, App->Kms.Fd, (off_t)Map.offset);

    if (Pixels == MAP_FAILED) {
        drm_mode_destroy_dumb Destroy{Dumb->handle};
        ioctl(App->Kms.Fd, DRM_IOCTL_MODE_DESTROY_DUMB, &Destroy);
        return nullptr;
    }

    memset(Pixels, 0, Dumb->size);

    return (uint8_t*)Pixels;
}

static void
KmsInitCursor()
{
    drm_get_cap Width{DRM_CAP_CURSOR_WIDTH, 0};
    drm_get_cap Height{DRM_CAP_CURSOR_HEIGHT, 0};
    if (ioctl(App->Kms.Fd, DRM_IOCTL_GET_CAP, &Width) != 0 || !Width.value)
        Width.value = 64;

    if (ioctl(App->Kms.Fd, DRM_IOCTL_GET_CAP, &Height) != 0 || !Height.value)
        Height.value = 64;

    uint32_t CursorWidth = (uint32_t)MIN(Width.value, (uint64_t)KMS_CURSOR_MAX);
    uint32_t CursorHeight = (uint32_t)MIN(Height.value, (uint64_t)KMS_CURSOR_MAX);

    for (uint32_t i = 0; i < KMS_CURSOR_BUFFERS; ++i) {
        drm_mode_create_dumb Dumb;
        uint8_t* Pixels = KmsCreateDumb(CursorWidth, CursorHeight, &Dumb);
        App->Kms.CursorHandles[i] = Dumb.handle;
        App->Kms.CursorPixels[i] = (uint32_t*)Pixels;
        if (!Pixels || Dumb.pitch != CursorWidth * 4) {
            LOG("nyla-wm kms: no %ux%u cursor buffer, drawing the cursor", CursorWidth, CursorHeight);
            return;
        }
    }

    App->Kms.CursorWidth = CursorWidth;
    App->Kms.CursorHeight = CursorHeight;
    App->Kms.CursorStale = true;
    LOG("nyla-wm kms: %ux%u cursor plane", CursorWidth, CursorHeight);
}

static void
KmsInit(alloc* Scratch, screen_info* Screen)
{
    ASSERT_ALWAYS(RhiGetCapabilities().Flags & Capability_ExportTexture, "rendering GPU cannot export dma-bufs");

    ASSERT_ALWAYS(ioctl(App->Kms.Fd, DRM_IOCTL_SET_MASTER, 0) == 0, "cannot become DRM master: %s", strerror(errno));

    drm_set_client_cap Planes{DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1};
    ASSERT_ALWAYS(ioctl(App->Kms.Fd, DRM_IOCTL_SET_CLIENT_CAP, &Planes) == 0);

    ASSERT_ALWAYS(KmsSelectScreen(Scratch, &App->Kms.Plan), "the connected screen is gone");
    App->Kms.Connector = App->Kms.Plan.Assignments[0].Connector;
    App->Kms.CrtcIndex = App->Kms.Plan.Assignments[0].CrtcIndex;
    App->Kms.Crtc = App->Kms.Crtcs[App->Kms.CrtcIndex];
    App->Kms.Mode = App->Kms.Plan.Assignments[0].Mode;
    ASSERT_ALWAYS(KmsFindModifiers(Scratch), "selected displays have no common scanout modifier");
    KmsInitCursor();

    App->Kms.Modeset = true;
    *Screen = App->Kms.Plan.Screen;
}

static uint64_t
KmsRefreshNs()
{
    uint32_t Refresh = DisplayRefresh(&App->Kms.Mode);

    return Refresh ? 1000000000000ull / Refresh : 0;
}

static bool
DisplayReady()
{
    return App->Kms.Active && App->Kms.Connected && !App->Kms.FlipPending;
}

static void
KmsSetScanout(uint32_t Shown, uint32_t Pending)
{
    if (Shown == App->ScanoutShown && Pending == App->ScanoutPending)
        return;

    App->ScanoutShown = Shown;
    App->ScanoutPending = Pending;
    ReleaseRetiredBackbuffers();
}

static uint32_t
DisplayCreateFramebuffer(backbuffer_pool* Info)
{
    DASSERT(Info->Format == DRM_FORMAT_XRGB8888 || Info->Format == DRM_FORMAT_ARGB8888);

    bool Supported = Info->Modifier == DRM_FORMAT_MOD_INVALID;
    for (uint32_t i = 0; i < App->Kms.ModifiersCount && !Supported; ++i)
        Supported = App->Kms.Modifiers[i] == Info->Modifier;

    if (!Supported) {
        LOG("nyla-wm kms: client buffer %ux%u modifier 0x%" PRIx64 " is not scanout capable on every display",
            Info->Width, Info->Height, Info->Modifier);
        return 0;
    }

    drm_prime_handle Prime{};
    Prime.fd = Info->Fd;
    if (ioctl(App->Kms.Fd, DRM_IOCTL_PRIME_FD_TO_HANDLE, &Prime) != 0) {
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

    bool Added = ioctl(App->Kms.Fd, DRM_IOCTL_MODE_ADDFB2, &Fb) == 0;
    if (!Added) {
        LOG("nyla-wm kms: client buffer %ux%u modifier 0x%" PRIx64 " cannot be scanned out: %s", Info->Width,
            Info->Height, Info->Modifier, strerror(errno));
    }

    drm_gem_close Close{};
    Close.handle = Prime.handle;
    ioctl(App->Kms.Fd, DRM_IOCTL_GEM_CLOSE, &Close);

    return Added ? Fb.fb_id : 0;
}

static void
DisplayFreeFramebuffer(backbuffer_pool* Pool)
{
    uint32_t Fb = Pool->ScanoutFb;
    Pool->ScanoutFb = 0;
    if (!Fb)
        return;

    drm_mode_closefb Close{};
    Close.fb_id = Fb;
    if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_CLOSEFB, &Close) == 0)
        return;

    ioctl(App->Kms.Fd, DRM_IOCTL_MODE_RMFB, &Fb);
    if (Pool->Handle == App->ScanoutShown || Pool->Handle == App->ScanoutPending) {
        App->Kms.Modeset = true;
        App->RenderDirty = true;
    }
}

static uint64_t
KmsVblankLeadNs()
{
    drm_mode_modeinfo* Mode = &App->Kms.Mode;
    if (!Mode->clock || Mode->vtotal <= Mode->vdisplay)
        return 0;

    return (uint64_t)(Mode->vtotal - Mode->vdisplay) * Mode->htotal * 1000000ull / Mode->clock;
}

static void
KmsUpdateFrameClock()
{
    kms* Display = &App->Kms;
    frame_clock* Clock = &App->FrameClock;
    uint64_t Now = PresentClockNs();
    uint64_t MonoUs = GetMonoTimeMicros();
    Clock->RefreshNs   = KmsRefreshNs();
    Clock->BlankingUs  = KmsVblankLeadNs() / 1000;
    Clock->VblankAt    = Display->VblankNs ? MonoUs + (int64_t)(Display->VblankNs - Now) / 1000 : 0;
    Clock->LandedAt    = Display->LandedNs ? MonoUs + (int64_t)(Display->LandedNs - Now) / 1000 : 0;
    Clock->LandedFrame = Display->LandedFrame;
}

static void
KmsReportSequence(drm_crtc_get_sequence* Sequence)
{
    uint64_t Now = PresentClockNs();
    uint64_t Ns = Sequence->active && Sequence->sequence_ns > 0 ? (uint64_t)Sequence->sequence_ns : 0;
    if (!KmsRefreshNs() || Ns > Now + KmsVblankLeadNs() || Now > Ns + KMS_VBLANK_VALID_NS)
        Ns = 0;

    App->Kms.VblankNs = Ns;
    KmsUpdateFrameClock();
}

static void
KmsReadVblank()
{
    drm_crtc_get_sequence Sequence{};
    Sequence.crtc_id = App->Kms.Crtc;
    if (ioctl(App->Kms.Fd, DRM_IOCTL_CRTC_GET_SEQUENCE, &Sequence) != 0)
        Sequence.active = 0;

    KmsReportSequence(&Sequence);
}

static uint64_t
KmsLandingNs(uint64_t QueuedNs)
{
    uint64_t Refresh = KmsRefreshNs();
    uint64_t Vblank = App->Kms.VblankNs;
    if (!Refresh || !Vblank)
        return 0;

    uint64_t Due = MAX(QueuedNs + KmsVblankLeadNs() + KMS_FLIP_LATCH_NS, App->Kms.LandedNs + Refresh / 2);
    if (Vblank >= Due)
        return Vblank - (Vblank - Due) / Refresh * Refresh;

    return Vblank + ((Due - Vblank - 1) / Refresh + 1) * Refresh;
}

static void
KmsFlipQueued(uint32_t Scanout)
{
    kms* Display = &App->Kms;
    Display->LandedNs = KmsLandingNs(Display->Flip.QueuedNs);
    if (!Display->LandedNs)
        Display->LandedFrame = 0;
    else if (!Scanout)
        Display->LandedFrame = App->FrameClock.Submitted;

    KmsUpdateFrameClock();

    if (Display->LandedNs && !Scanout)
        FrameClockLanded();
}

static bool
KmsPresent(uint32_t Fb, uint32_t Scanout)
{
    App->Kms.Flip = kms_flip{};
    App->Kms.Flip.Direct = Scanout != 0;
    App->Kms.Flip.Modeset = App->Kms.Modeset;
    if (App->Kms.Modeset) {
        DASSERT(!Scanout);
        for (uint32_t i = 0; i < App->Kms.CrtcsCount; ++i) {
            bool Used = false;
            for (uint32_t j = 0; j < App->Kms.Plan.Count; ++j)
                Used = Used || App->Kms.Plan.Assignments[j].CrtcIndex == i;

            if (!Used) {
                drm_mode_crtc Disabled{};
                Disabled.crtc_id = App->Kms.Crtcs[i];
                ioctl(App->Kms.Fd, DRM_IOCTL_MODE_SETCRTC, &Disabled);
            }
        }

        for (uint32_t i = 0; i < App->Kms.Plan.Count; ++i) {
            display_assignment* Assignment = &App->Kms.Plan.Assignments[i];
            drm_mode_crtc Crtc{};
            Crtc.set_connectors_ptr = (uint64_t)(uintptr_t)&Assignment->Connector;
            Crtc.count_connectors = 1;
            Crtc.crtc_id = App->Kms.Crtcs[Assignment->CrtcIndex];
            Crtc.fb_id = Fb;
            Crtc.mode_valid = 1;
            Crtc.mode = Assignment->Mode;
            if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_SETCRTC, &Crtc) != 0) {
                LOG("nyla-wm kms: connector %u SETCRTC failed: %s", Assignment->Connector, strerror(errno));
                App->Kms.Connected = false;
                App->Kms.TopologyKnown = false;
                return false;
            }

            drm_mode_crtc Active{};
            Active.crtc_id = Crtc.crtc_id;
            if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_GETCRTC, &Active) == 0) {
                LOG("nyla-wm kms: connector %u crtc %u active %ux%u at %u,%u fb %u requested %ux%u fb %u",
                    Assignment->Connector, Active.crtc_id, Active.mode.hdisplay, Active.mode.vdisplay, Active.x,
                    Active.y, Active.fb_id, Assignment->Mode.hdisplay, Assignment->Mode.vdisplay, Crtc.fb_id);
            }
        }

        App->Kms.Modeset = false;
        App->Kms.LandedNs = 0;
        App->Kms.LandedFrame = 0;
        MetricsAdd(&App->Metrics.Handle, App->Metrics.Modesets, 1);
        App->Kms.CursorStale = true;
        KmsSetScanout(0, 0);
        KmsReadVblank();
        return true;
    }

    App->Kms.Flip.QueuedNs = PresentClockNs();

    App->Kms.PendingFlips = 0;
    App->Kms.FlipStarted = GetMonoTimeMillis();
    KmsSetScanout(App->ScanoutShown, Scanout);
    for (uint32_t i = 0; i < App->Kms.Plan.Count; ++i) {
        drm_mode_crtc_page_flip Flip{};
        Flip.crtc_id = App->Kms.Crtcs[App->Kms.Plan.Assignments[i].CrtcIndex];
        Flip.fb_id = Fb;
        Flip.flags = DRM_MODE_PAGE_FLIP_EVENT;
        Flip.user_data = App->Kms.Generation;
        if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_PAGE_FLIP, &Flip) != 0) {
            LOG("nyla-wm kms: page flip failed: %s", strerror(errno));
            if (!Scanout)
                App->Kms.Modeset = true;
        } else {
            ++App->Kms.PendingFlips;
        }
    }

    App->Kms.FlipPending = App->Kms.PendingFlips != 0;
    if (!App->Kms.FlipPending)
        KmsSetScanout(App->ScanoutShown, 0);

    if (App->Kms.PendingFlips != App->Kms.Plan.Count) {
        App->Kms.LandedNs = 0;
        App->Kms.LandedFrame = 0;
        return false;
    }

    KmsReadVblank();
    KmsFlipQueued(Scanout);
    return true;
}

static bool
KmsCursor(uint32_t Flags, uint32_t Handle, int32_t X, int32_t Y, int32_t HotspotX, int32_t HotspotY)
{
    for (uint32_t i = 0; i < App->Kms.Plan.Count; ++i) {
        drm_mode_cursor2 Cursor{};
        Cursor.flags = Flags;
        Cursor.crtc_id = App->Kms.Crtcs[App->Kms.Plan.Assignments[i].CrtcIndex];
        Cursor.x = X;
        Cursor.y = Y;
        Cursor.width = App->Kms.CursorWidth;
        Cursor.height = App->Kms.CursorHeight;
        Cursor.handle = Handle;
        Cursor.hot_x = HotspotX;
        Cursor.hot_y = HotspotY;
        if (ioctl(App->Kms.Fd, DRM_IOCTL_MODE_CURSOR2, &Cursor) == 0)
            continue;

        if (errno == EACCES || errno == EPERM || errno == EINTR || errno == EBUSY) {
            App->Kms.CursorStale = true;
            return false;
        }

        LOG("nyla-wm kms: cursor plane failed: %s; drawing the cursor", strerror(errno));
        App->Kms.CursorFailed = true;
        return false;
    }

    return true;
}

static uint64_t
KmsCursorDueNs(uint64_t Now)
{
    uint64_t Refresh = KmsRefreshNs();
    uint64_t Lead = KmsVblankLeadNs() + App->CursorCostNs + Refresh / 20;
    if (!Refresh || !App->Kms.VblankNs || Now > App->Kms.VblankNs + KMS_VBLANK_VALID_NS || Lead >= Refresh)
        return Now;

    uint64_t Vblank = App->Kms.VblankNs;
    if (Now + Lead > Vblank)
        Vblank += ((Now + Lead - Vblank) / Refresh + 1) * Refresh;

    return Vblank - Lead;
}

static void
KmsDispatch()
{
    uint8_t Buffer[1024];
    ssize_t Size = read(App->Kms.Fd, Buffer, sizeof(Buffer));
    uint64_t ReceivedNs = PresentClockNs();

    for (ssize_t At = 0; At + (ssize_t)sizeof(drm_event) <= Size;) {
        drm_event* Event = (drm_event*)(Buffer + At);
        if (Event->length < sizeof(drm_event) || At + Event->length > Size)
            break;

        if (Event->type == DRM_EVENT_FLIP_COMPLETE && Event->length >= sizeof(drm_event_vblank)) {
            drm_event_vblank* EventFlip = (drm_event_vblank*)Event;
            if (EventFlip->user_data == App->Kms.Generation && App->Kms.FlipPending) {
                kms_flip* Flip = &App->Kms.Flip;
                if (EventFlip->crtc_id == App->Kms.Crtc || (!EventFlip->crtc_id && App->Kms.Plan.Count == 1))
                    Flip->ReceivedNs = ReceivedNs;

                App->Kms.FlipPending = --App->Kms.PendingFlips != 0;
                if (!App->Kms.FlipPending) {
                    Flip->CompletedNs = ReceivedNs;
                    App->CursorScheduled = false;
                    KmsSetScanout(App->ScanoutPending, 0);
                    KmsReadVblank();
                    MetricsSet(&App->Metrics.Handle, App->Metrics.FlipIntervalRef, (int64_t)KmsRefreshNs());
                }
            }
        }

        At += Event->length;
    }
}

static void
DisplayAcquire(uint64_t Now)
{
    if (!App->Kms.AcquireAt || App->Kms.AcquireAt > Now)
        return;

    if (ioctl(App->Kms.Fd, DRM_IOCTL_SET_MASTER, 0) != 0) {
        App->Kms.AcquireAt = Now + KMS_ACQUIRE_RETRY_MS;
        return;
    }

    ++App->Kms.Generation;
    App->Kms.AcquireAt = 0;
    App->Kms.Active = true;
    App->Kms.Modeset = true;
    App->Kms.FlipPending = false;
    App->Kms.CursorStale = true;
    App->Kms.Hotplug = true;
    App->RenderDirty = true;
    LOG("nyla-wm kms: acquired display");
}

static void
KmsHandleSignals()
{
    signalfd_siginfo Info;

    while (read(App->Kms.Signals, &Info, sizeof(Info)) == sizeof(Info)) {
        if (Info.ssi_signo == KMS_RELEASE_SIGNAL) {
            App->Kms.Active    = false;
            App->Kms.AcquireAt = 0;
            InputSetSuspended(true);
            ioctl(App->Kms.Fd, DRM_IOCTL_DROP_MASTER, 0);
            ioctl(App->Kms.Tty, VT_RELDISP, 1);
            LOG("nyla-wm kms: released VT");
        } else if (Info.ssi_signo == KMS_ACQUIRE_SIGNAL) {
            ioctl(App->Kms.Tty, VT_RELDISP, VT_ACKACQ);
            App->Kms.AcquireAt = GetMonoTimeMillis();
            InputSetSuspended(false);
            LOG("nyla-wm kms: acquired VT");
        }
    }
}

static bool
KmsIsHotplug(char* Message, uint64_t Size)
{
    bool Screen = false;
    bool Hotplug = false;
    for (uint64_t At = 0; At < Size;) {
        uint64_t Length = strnlen(Message + At, Size - At);
        if (At + Length == Size)
            break;

        Screen = Screen || !strcmp(Message + At, "SUBSYSTEM=drm");
        Hotplug = Hotplug || !strcmp(Message + At, "HOTPLUG=1");
        At += Length + 1;
    }

    return Screen && Hotplug;
}

static void
KmsReadHotplug()
{
    char Message[8 << 10];

    for (;;) {
        ssize_t Size = recv(App->Kms.HotplugFd, Message, sizeof(Message), 0);
        if (Size >= 0) {
            App->Kms.Hotplug = App->Kms.Hotplug || KmsIsHotplug(Message, (uint64_t)Size);
            continue;
        }

        if (errno == ENOBUFS)
            App->Kms.Hotplug = true;
        else if (errno != EINTR)
            break;
    }
}

static bool
DisplayConnected()
{
    return App->Kms.Active && App->Kms.Connected;
}

static bool
DisplayFlipDone()
{
    return !App->Kms.FlipPending;
}

static uint64_t
DisplayShownNs()
{
    kms* Display = &App->Kms;
    kms_flip* Flip = &Display->Flip;
    uint64_t Ns = PresentClockNs();
    if (Flip->CompletedNs)
        Ns = Display->LandedNs ? Display->LandedNs : Flip->CompletedNs;

    wm_metrics* Id = &App->Metrics;
    metrics* Metrics = &Id->Handle;
    uint32_t Frame = Flip->Direct ? Id->FlipDirect : Id->FlipCompose;
    uint64_t Time = GetMonoTimeNanos();
    MetricsEventAt(Metrics, Flip->Modeset ? Id->FlipModeset : Frame, Time, App->Frame);
    MetricsEventAt(Metrics, Flip->CompletedNs ? Id->FlipFeedback : Id->FlipFallback, Time, Ns);
    if (Flip->QueuedNs)
        MetricsEventAt(Metrics, Id->FlipQueued, Time, Flip->QueuedNs);

    if (Flip->ReceivedNs && Flip->CompletedNs)
        MetricsEventAt(Metrics, Id->FlipReceived, Time, Flip->ReceivedNs);

    *Flip = kms_flip{};
    return Ns;
}

static bool
DisplayFrameLost()
{
    return App->Kms.Modeset || !App->Kms.Connected;
}

static bool
DisplayPresent()
{
    return DisplayConnected() && KmsPresent(App->Kms.Framebuffers[App->OutputIndex], 0);
}

static bool
DisplayScanout(backbuffer_pool* Pool)
{
    return KmsPresent(Pool->ScanoutFb, Pool->Handle);
}

static bool
DisplayRefreshWanted()
{
    return App->Kms.ToggleMirror || App->Kms.Hotplug;
}

static uint64_t
DisplayWakeAt()
{
    return App->Kms.AcquireAt;
}

static void
DisplayWatch()
{
    IoUringWatch(IoUringEvent_Kms, App->Kms.Fd);
    IoUringWatch(IoUringEvent_KmsSignals, App->Kms.Signals);
    IoUringWatch(IoUringEvent_KmsHotplug, App->Kms.HotplugFd);
    IoUringWatch(IoUringEvent_Input, libinput_get_fd(App->Libinput));
    IoUringWatch(IoUringEvent_InputDirectory, App->InputInotify);
}

static void
DisplayDispatch()
{
    if (IoUringTake(IoUringEvent_Kms))
        KmsDispatch();

    if (IoUringTake(IoUringEvent_KmsSignals))
        KmsHandleSignals();

    if (IoUringTake(IoUringEvent_KmsHotplug))
        KmsReadHotplug();

    if (IoUringTake(IoUringEvent_Input))
        InputDispatch();

    if (IoUringTake(IoUringEvent_InputDirectory))
        InputDirectoryChanged();
}
