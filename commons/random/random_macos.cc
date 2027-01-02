static bool
RandomBytes(uint8_t* Data, uint64_t Size)
{
    for (uint64_t At = 0; At < Size; At += 256) {
        if (getentropy(Data + At, Size - At < 256 ? Size - At : 256))
            return false;
    }

    return true;
}
