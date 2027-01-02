static const char*
ListenDisplay(bool Session, char* Name, uint32_t NameSize)
{
    char DefaultDirectory[64];
    snprintf(DefaultDirectory, sizeof(DefaultDirectory), "/run/user/%u%s", (uint32_t)getuid(), Session ? "" : "/nyla");
    char* Directory = Session ? getenv("XDG_RUNTIME_DIR") : nullptr;
    if (!Directory || !Directory[0])
        Directory = DefaultDirectory;

    if (!Session && mkdir(Directory, 0700) < 0 && errno != EEXIST)
        return nullptr;

    struct stat Info{};
    if (lstat(Directory, &Info) < 0 || !S_ISDIR(Info.st_mode) || Info.st_uid != getuid() || (Info.st_mode & 077))
        return nullptr;

    for (uint32_t i = Session ? 0 : 1; i < 32; ++i) {
        if (snprintf(Name, NameSize, "%s/wayland-%u", Directory, i) >= (int)NameSize)
            return nullptr;

        if (WaylandListen(Name))
            return Session ? strrchr(Name, '/') + 1 : Name;
    }

    return nullptr;
}

static void
UserInit1()
{
    App = PUSH_ALLOC(&PermanentAlloc, wm, 1);

    std_args Args = ParseStdArgs();
#if defined(BUILD_KMS)
    if (Args.Count == 1 || fcntl(9, F_GETFD) < 0) {
        fprintf(stderr, "start the desktop with nyla-session\n");
        exit(2);
    }
#endif

    if (Args.Count > 1) {
        bool Session = !strcmp(Args.Values[1], "--session-apps") || !strcmp(Args.Values[1], "--session");
        if (Args.Count == 2 || !Session) {
            fprintf(stderr, "start the desktop with nyla-session\n");
            exit(2);
        }

        bool Slots = !strcmp(Args.Values[1], "--session-apps");
        for (uint32_t i = 2; Slots && i < (uint32_t)Args.Count; ++i) {
            char* Slot = Args.Values[i];
            if (i - 2 >= MAX_SLOTS || Slot[0] < '1' || Slot[0] > '9' || Slot[1] != ':') {
                fprintf(stderr, "usage: --session-apps <workspace 1-9>:[full:]<program>..., at most %u\n", MAX_SLOTS);
                exit(2);
            }
        }
    }

    signal(SIGPIPE, SIG_IGN);

    WmInit();
    InputOpenDevices();
    DisplayOpenMetrics();
    WmMetricsInit();

    char RuntimeName[108];
    const char* Display = ListenDisplay(Args.Count > 1, RuntimeName, sizeof(RuntimeName));
    ASSERT_ALWAYS(Display, "no free wayland socket");
    setenv("WAYLAND_DISPLAY", Display, 1);
    setenv("XDG_SESSION_TYPE", "wayland", 1);
    setenv("XDG_CURRENT_DESKTOP", "nyla-wm", 1);
    setenv("XDG_SESSION_DESKTOP", "nyla-wm", 1);
    unsetenv("DISPLAY");
    LOG("nyla-wm: listening on %s", Display);

    DisplayPublishSession();
}

static void
UserInit2()
{
    WmStart();
}

static void
UserMain()
{
    std_args Args = ParseStdArgs();
    if (Args.Count > 1 && !strcmp(Args.Values[1], "--session-apps")) {
        for (char** Slot = Args.Values + 2; *Slot; ++Slot) {
            char* Program = *Slot + 2;
            bool FullWidth = !strncmp(Program, "full:", 5);
            if (FullWidth)
                Program += 5;

            const char* Argv[] = {Program, nullptr};
            pid_t Pid = LaunchProgram(Argv);
            char* Name = strrchr(Program, '/');
            if (Pid > 0)
                LayoutAddSlot(&App->Layout, (uint32_t)(**Slot - '1'), FullWidth, Pid, Name ? Name + 1 : Program);
        }

        LayoutChanged(false);
    } else if (Args.Count > 1) {
        LaunchProgram((const char**)(Args.Values + 2));
    }

    for (;;)
        WmDispatch(-1);
}
