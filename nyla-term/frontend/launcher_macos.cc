static bool
LauncherExecutablePath(char* Executable, uint32_t Capacity)
{
    return _NSGetExecutablePath(Executable, &Capacity) == 0;
}
