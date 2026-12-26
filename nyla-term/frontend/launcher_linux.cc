static bool
LauncherExecutablePath(char* Executable, uint32_t Capacity)
{
    ssize_t Length = readlink("/proc/self/exe", Executable, Capacity - 1);
    bool Found = Length > 0 && Length < Capacity - 1;
    if (Found)
        Executable[Length] = 0;

    return Found;
}
