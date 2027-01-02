static bool
ZstdFits(alloc* Alloc, uint64_t Size, uint64_t Alignment, uint64_t WorkspaceSize)
{
    DASSERT(Alignment && !(Alignment & (Alignment - 1)));

    uint64_t Available = Alloc->End - Alloc->At;
    uint64_t Padding = -(uintptr_t)Alloc->At & (Alignment - 1);
    if (Padding > Available || Size > Available - Padding)
        return false;

    uint64_t WorkspacePadding = -((uintptr_t)Alloc->At + Padding + Size) & 7;
    Available -= Padding + Size;

    return WorkspacePadding <= Available && WorkspaceSize <= Available - WorkspacePadding;
}

static bool
ZstdCompress(alloc* Alloc, byteview Input, int Level, byteview* Output)
{
    if (ZSTD_versionNumber() != ZSTD_VERSION_NUMBER)
        return false;

    size_t Capacity = ZSTD_compressBound(Input.Size);
    size_t WorkspaceSize = ZSTD_estimateCCtxSize(Level);
    if (ZSTD_isError(Capacity) || ZSTD_isError(WorkspaceSize) || !ZstdFits(Alloc, Capacity, 1, WorkspaceSize))
        return false;

    uint8_t* Mark = Alloc->At;
    uint8_t* Data = PushAllocUninitialized(Alloc, 1, Capacity, 1);
    void* Workspace = PushAllocUninitialized(Alloc, 1, WorkspaceSize, 8);
    ZSTD_CCtx* Context = ZSTD_initStaticCCtx(Workspace, WorkspaceSize);
    bool Ready = Context && !ZSTD_isError(ZSTD_CCtx_reset(Context, ZSTD_reset_session_and_parameters)) &&
                 !ZSTD_isError(ZSTD_CCtx_setParameter(Context, ZSTD_c_compressionLevel, Level)) &&
                 !ZSTD_isError(ZSTD_CCtx_setParameter(Context, ZSTD_c_checksumFlag, 1));
    size_t Size = Ready ? ZSTD_compress2(Context, Data, Capacity, Input.Data, Input.Size) : ZSTD_CONTENTSIZE_ERROR;
    if (ZSTD_isError(Size)) {
        Alloc->At = Mark;
        return false;
    }

    Alloc->At = Data + Size;
    *Output = byteview{Data, Size};

    return true;
}

static bool
ZstdDecompress(alloc* Alloc, byteview Input, uint64_t Limit, uint64_t Alignment, byteview* Output)
{
    if (ZSTD_versionNumber() != ZSTD_VERSION_NUMBER)
        return false;

    uint64_t Size = ZSTD_getFrameContentSize(Input.Data, Input.Size);
    size_t FrameSize = ZSTD_findFrameCompressedSize(Input.Data, Input.Size);
    size_t WorkspaceSize = ZSTD_estimateDCtxSize();
    if (Size == ZSTD_CONTENTSIZE_ERROR || Size == ZSTD_CONTENTSIZE_UNKNOWN || Size > Limit ||
        ZSTD_isError(FrameSize) || FrameSize != Input.Size || ZSTD_isError(WorkspaceSize) ||
        !ZstdFits(Alloc, Size, Alignment, WorkspaceSize))
        return false;

    uint8_t* Mark = Alloc->At;
    uint8_t* Data = PushAllocUninitialized(Alloc, 1, Size, Alignment);
    uint8_t* End = Alloc->At;
    void* Workspace = PushAllocUninitialized(Alloc, 1, WorkspaceSize, 8);
    ZSTD_DCtx* Context = ZSTD_initStaticDCtx(Workspace, WorkspaceSize);
    size_t Result = Context ? ZSTD_decompressDCtx(Context, Data, Size, Input.Data, Input.Size) : ZSTD_CONTENTSIZE_ERROR;
    if (ZSTD_isError(Result) || Result != Size) {
        Alloc->At = Mark;
        return false;
    }

    Alloc->At = End;
    *Output = byteview{Data, Size};

    return true;
}
