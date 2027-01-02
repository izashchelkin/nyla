static bool
RandomBytes(uint8_t* Data, uint64_t Size)
{
    return BCRYPT_SUCCESS(BCryptGenRandom(nullptr, Data, (ULONG)Size, BCRYPT_USE_SYSTEM_PREFERRED_RNG));
}
