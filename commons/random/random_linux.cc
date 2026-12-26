static bool
RandomBytes(uint8_t* Data, uint64_t Size)
{
    return getrandom(Data, Size, 0) == (ssize_t)Size;
}
