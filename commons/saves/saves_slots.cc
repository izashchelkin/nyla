static void
SaveMakeDirectories(char* Path)
{
    for (char* At = Path + 1; *At; ++At) {
        if (*At != '/' && *At != '\\')
            continue;

        char Separator = *At;
        *At = 0;
        SaveMakeDirectory(Path);
        *At = Separator;
    }

    SaveMakeDirectory(Path);
}

static bool
SaveBlobRead(const char* Name, void* Data, uint64_t Size)
{
    if (!Saves.Directory[0])
        return false;

    char Path[SAVE_PATH_CAPACITY];
    snprintf(Path, sizeof(Path), "%s/%s.sav", Saves.Directory, Name);

    return SaveFileRead(Path, Data, Size);
}

static bool
SaveBlobWrite(const char* Name, void* Data, uint64_t Size)
{
    if (!Saves.Directory[0])
        return false;

    char Path[SAVE_PATH_CAPACITY];
    char Temp[SAVE_PATH_CAPACITY];
    snprintf(Path, sizeof(Path), "%s/%s.sav", Saves.Directory, Name);
    snprintf(Temp, sizeof(Temp), "%s/%s.tmp", Saves.Directory, Name);

    return SaveFileWrite(Temp, Path, Data, Size);
}

static void
SaveSlotName(char* Name, uint32_t Slot)
{
    DASSERT(Slot < Saves.SlotCount, "save slot %u out of %u", Slot, Saves.SlotCount);

    snprintf(Name, SAVE_FILE_NAME_CAPACITY, "slot%u", Slot);
}

static void
SaveInit(save_desc* Desc)
{
    DASSERT(Desc->Name && Desc->Name[0]);
    DASSERT(Desc->SlotCount && Desc->SlotSize);

    uint64_t Limit = DeviceGetSaveBudget();
    DASSERT(!Limit || (Desc->SharedSize <= Limit && Desc->SlotSize <= (Limit - Desc->SharedSize) / Desc->SlotCount),
            "save budget exceeded");

    Saves = save_state{};
    Saves.SlotCount = Desc->SlotCount;
    Saves.SlotSize = Desc->SlotSize;
    Saves.SharedSize = Desc->SharedSize;

    char Base[SAVE_PATH_CAPACITY];
    if (!SaveBaseDirectory(Base))
        return;

    int Size = snprintf(Saves.Directory, SAVE_PATH_CAPACITY, "%s/%s/save", Base, Desc->Name);
    if (Size <= 0 || Size >= SAVE_PATH_CAPACITY - SAVE_FILE_NAME_CAPACITY) {
        Saves.Directory[0] = 0;
        return;
    }

    SaveMakeDirectories(Saves.Directory);
}

static void
SaveSelectSlot(uint32_t Slot)
{
    DASSERT(Slot < Saves.SlotCount, "save slot %u out of %u", Slot, Saves.SlotCount);

    Saves.Slot = Slot;
    Saves.Selected = true;
}

static bool
SaveRead(void* Data, uint64_t Size)
{
    DASSERT(Saves.Selected, "no save slot selected");
    DASSERT(Size && Size <= Saves.SlotSize);

    char Name[SAVE_FILE_NAME_CAPACITY];
    SaveSlotName(Name, Saves.Slot);

    return SaveBlobRead(Name, Data, Size);
}

static bool
SaveWrite(void* Data, uint64_t Size)
{
    DASSERT(Saves.Selected, "no save slot selected");
    DASSERT(Size && Size <= Saves.SlotSize);

    char Name[SAVE_FILE_NAME_CAPACITY];
    SaveSlotName(Name, Saves.Slot);

    return SaveBlobWrite(Name, Data, Size);
}

static bool
SavePeekSlot(uint32_t Slot, void* Data, uint64_t Size)
{
    DASSERT(Size && Size <= Saves.SlotSize);

    char Name[SAVE_FILE_NAME_CAPACITY];
    SaveSlotName(Name, Slot);

    return SaveBlobRead(Name, Data, Size);
}

static void
SaveDeleteSlot(uint32_t Slot)
{
    char Name[SAVE_FILE_NAME_CAPACITY];
    SaveSlotName(Name, Slot);

    if (!Saves.Directory[0])
        return;

    char Path[SAVE_PATH_CAPACITY];
    snprintf(Path, sizeof(Path), "%s/%s.sav", Saves.Directory, Name);
    SaveFileDelete(Path);
}

static bool
SaveReadShared(void* Data, uint64_t Size)
{
    DASSERT(Size && Size <= Saves.SharedSize);

    return SaveBlobRead("shared", Data, Size);
}

static bool
SaveWriteShared(void* Data, uint64_t Size)
{
    DASSERT(Size && Size <= Saves.SharedSize);

    return SaveBlobWrite("shared", Data, Size);
}
