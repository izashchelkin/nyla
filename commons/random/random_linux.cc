static bool
RandomBytes(uint8_t* Data, uint64_t Size)
{
    while (Size) {
        ssize_t Got = getrandom(Data, Size, 0);
        if (Got < 0 && errno == EINTR)
            continue;

        if (Got <= 0)
            return false;

        Data += Got;
        Size -= (uint64_t)Got;
    }

    return true;
}
