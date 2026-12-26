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
StopDesktopPortals()
{
    const char* Services[] = {"string:xdg-desktop-portal.service", "string:xdg-desktop-portal-wlr.service",
                              "string:xdg-desktop-portal-gtk.service"};
    for (const char* Service : Services) {
        const char* Argv[] = {"dbus-send", "--session", "--type=method_call",
                              "--dest=org.freedesktop.systemd1", "/org/freedesktop/systemd1",
                              "org.freedesktop.systemd1.Manager.StopUnit", Service, "string:replace", nullptr};
        SpawnProcess(Argv, false);
    }
}

static bool
UpdateActivationEnvironment(bool Systemd)
{
    const char* Argv[] = {"dbus-update-activation-environment",
                          Systemd ? "--systemd" : "XDG_RUNTIME_DIR", "WAYLAND_DISPLAY",
                          "XDG_SESSION_TYPE", "XDG_CURRENT_DESKTOP", "XDG_SESSION_DESKTOP",
                          nullptr};

    pid_t Pid = SpawnProcess(Argv, false);
    if (Pid < 0)
        return false;

    int Status = 0;
    return waitpid(Pid, &Status, 0) == Pid && WIFEXITED(Status) && WEXITSTATUS(Status) == 0;
}

static void
UserInit()
{
}

static void
UserMain()
{
    std_args Args = ParseStdArgs();
    bool Headless = Args.Count > 1 && !strcmp(Args.Values[1], "--headless");
    int Next = Headless ? 2 : 1;

    char** Startup = nullptr;
    bool StartupApps = false;
    if (Args.Count > Next) {
        StartupApps = !strcmp(Args.Values[Next], "--session-apps");
        if (Args.Count == Next + 1 || (!StartupApps && strcmp(Args.Values[Next], "--session"))) {
            fprintf(stderr, "usage: nyla-wm [--headless] [--session command [args...] | --session-apps program...]\n");
            exit(2);
        }
        Startup = Args.Values + Next + 1;
    }

    signal(SIGPIPE, SIG_IGN);

    WmInit(Headless);
    WmMetricsInit();

    char RuntimeName[108];
    const char* Display = ListenDisplay(Startup != nullptr, RuntimeName, sizeof(RuntimeName));
    ASSERT_ALWAYS(Display, "no free wayland socket");
    setenv("WAYLAND_DISPLAY", Display, 1);
    setenv("XDG_SESSION_TYPE", "wayland", 1);
    setenv("XDG_CURRENT_DESKTOP", "nyla-wm", 1);
    setenv("XDG_SESSION_DESKTOP", "nyla-wm", 1);
    unsetenv("DISPLAY");
    LOG("nyla-wm: listening on %s", Display);

    if (Startup) {
        if (!UpdateActivationEnvironment(false)) {
            fprintf(stderr, "nyla-wm: cannot initialize the session bus\n");
            exit(1);
        }
    } else if (!Headless) {
        if (UpdateActivationEnvironment(true))
            StopDesktopPortals();
    }

    WmStart();

    if (StartupApps) {
        for (char** Program = Startup; *Program; ++Program) {
            const char* Argv[] = {*Program, nullptr};
            LaunchProgram(Argv);
        }
    } else if (Startup) {
        LaunchProgram((const char**)Startup);
    }

    for (;;)
        WmDispatch(-1);
}
