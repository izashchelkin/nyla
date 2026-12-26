static bool
ShareFileTry(alloc* Scratch, const char* Path, uint64_t ReadCapacity, share_file_accept* Accept, void* Context)
{
    uint8_t* Data = nullptr;
    uint64_t Size = 0;
    if (ReadCapacity)
        return FileRead(Scratch, Path, ReadCapacity, &Data, &Size) && Accept(Context, Data, Size);

    if (!FileMap(Scratch, Path, &Data, &Size))
        return false;

    if (Accept(Context, Data, Size))
        return true;

    FileUnmap(Data, Size);

    return false;
}

static bool
ShareFileSearch(alloc* Scratch, const char* Directory, const char* Name, uint64_t ReadCapacity, share_file_accept* Accept,
                void* Context)
{
    char* Path = PUSH_ALLOC_UNINITIALIZED(Scratch, char, SHARE_PATH_CAPACITY);
    char* Base = ShareExecutableBase(Scratch, Path);
    if (!Base)
        return false;

    const char* Locations[] = {"../share/", "../../share/"};
    size_t Capacity = SHARE_PATH_CAPACITY - (Base + 1 - Path);
    for (const char* Location : Locations) {
        int Size = snprintf(Base + 1, Capacity, "%s%s%s", Location, Directory, Name);
        if (Size > 0 && (size_t)Size < Capacity && ShareFileTry(Scratch, Path, ReadCapacity, Accept, Context))
            return true;
    }

    for (share_root* Root = ShareSystemRoots(Scratch); Root; Root = Root->Next) {
        int Size = snprintf(Path, SHARE_PATH_CAPACITY, "%s%s%s", Root->Path, Directory, Name);
        if (Size > 0 && (size_t)Size < SHARE_PATH_CAPACITY && ShareFileTry(Scratch, Path, ReadCapacity, Accept, Context))
            return true;
    }

    return false;
}

static bool
ShareFileOpen(alloc* Scratch, const char* Directory, const char* Name, share_file_accept* Accept, void* Context)
{
    uint8_t* Mark = Scratch->At;
    bool Found = ShareFileSearch(Scratch, Directory, Name, 0, Accept, Context);
    Scratch->At = Mark;

    return Found;
}

static bool
ShareFileRead(alloc* Scratch, const char* Directory, const char* Name, uint64_t Capacity, share_file_accept* Accept,
              void* Context)
{
    DASSERT(Capacity);
    uint8_t* Mark = Scratch->At;
    bool Found = ShareFileSearch(Scratch, Directory, Name, Capacity, Accept, Context);
    Scratch->At = Mark;

    return Found;
}
