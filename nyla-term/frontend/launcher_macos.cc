static bool
LauncherExecutablePath(char* Executable, uint32_t Capacity)
{
    return _NSGetExecutablePath(Executable, &Capacity) == 0;
}

static void
ExecBackend(const char* Executable, const char* Path, const char* Command, const char* Lock)
{
    execl(Executable, Executable, Path, Command, "--startup-lock", Lock, (char*)nullptr);
}
