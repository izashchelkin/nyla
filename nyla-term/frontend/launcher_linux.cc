static bool
LauncherExecutablePath(char* Executable, uint32_t Capacity)
{
    ssize_t Length = readlink("/proc/self/exe", Executable, Capacity - 1);
    bool Found = Length > 0 && Length < Capacity - 1;
    if (Found)
        Executable[Length] = 0;

    return Found;
}

static void
ExecBackend(const char* Executable, const char* Path, const char* Command, const char* Lock)
{
    const char* Runtime = getenv("XDG_RUNTIME_DIR");
    char Manager[4096];
    if (Runtime && snprintf(Manager, sizeof(Manager), "%s/systemd/private", Runtime) < (int)sizeof(Manager) &&
        access(Manager, F_OK) == 0) {
        execl("/usr/bin/systemd-run", "systemd-run", "--user", "--scope", "--quiet", "--expand-environment=no",
              "--", Executable, Path, Command, "--startup-lock", Lock, (char*)nullptr);
    } else {
        execl(Executable, Executable, Path, Command, "--startup-lock", Lock, (char*)nullptr);
    }
}
