static bool
MetricsFileReserve(int Fd, uint64_t Size)
{
    struct stat Info{};
    struct statvfs Volume{};
    if (fstat(Fd, &Info) != 0 || fstatvfs(Fd, &Volume) != 0)
        return false;

    uint64_t Reserved = (uint64_t)Info.st_blocks * 512;
    uint64_t Missing = Size > Reserved ? Size - Reserved : 0;
    if ((uint64_t)Volume.f_bavail * Volume.f_frsize < Missing)
        return false;

    return posix_fallocate(Fd, 0, (off_t)Size) == 0;
}
