static bool
AssetRead(alloc* Alloc, const char* Path, uint64_t Align, byteview* Bytes)
{
#if defined(DEVICE_PROFILE_SWITCH1)
    DASSERT(AssetRoot[0], "call AssetSetRoot before reading assets");
#ifndef NDEBUG
    bool Relative = !AssetPathIsAbsolute(Path) && !strstr(Path, "..");
    DASSERT(Relative, "asset path must be relative: %s", Path);
#endif
#endif

    char Full[ASSET_PATH_CAPACITY];
    int Length = 0;
    if (AssetPathIsAbsolute(Path) || !AssetRoot[0]) {
        Length = snprintf(Full, ASSET_PATH_CAPACITY, "%s", Path);
    } else {
        Length = snprintf(Full, ASSET_PATH_CAPACITY, "%s/%s", AssetRoot, Path);
    }

    if (Length <= 0 || Length >= ASSET_PATH_CAPACITY)
        return false;

    asset_file File;
    uint64_t Size = 0;
    if (!AssetFileOpen(Full, &File, &Size))
        return false;

    uint8_t* SavedAt = Alloc->At;
    uint8_t* AlignedAt = ALIGN_UP(SavedAt, Align);
    uint8_t* Data = nullptr;
    uint64_t Total = 0;
    if (Size && AlignedAt <= Alloc->End && Size < (uint64_t)(Alloc->End - AlignedAt))
        Data = PushAllocUninitialized(Alloc, 1, Size + 1, Align);

    if (Data)
        Total = AssetFileRead(File, Data, Size);

    AssetFileClose(File);

    if (!Data || Total != Size) {
        Alloc->At = SavedAt;
        return false;
    }

    Data[Size] = 0;
    *Bytes = byteview{Data, Size};

    return true;
}
