static D3D12_CPU_DESCRIPTOR_HANDLE
RtvHandle(uint32_t Index)
{
    D3D12_CPU_DESCRIPTOR_HANDLE Handle = RhiState->RtvHeap->GetCPUDescriptorHandleForHeapStart();
    Handle.ptr += (SIZE_T)Index * RhiState->RtvDescriptorSize;

    return Handle;
}

static D3D12_CPU_DESCRIPTOR_HANDLE
DsvHandle(uint32_t Index)
{
    D3D12_CPU_DESCRIPTOR_HANDLE Handle = RhiState->DsvHeap->GetCPUDescriptorHandleForHeapStart();
    Handle.ptr += (SIZE_T)Index * RhiState->DsvDescriptorSize;

    return Handle;
}

static D3D12_CPU_DESCRIPTOR_HANDLE
SrvCpuHandle(uint32_t Index)
{
    D3D12_CPU_DESCRIPTOR_HANDLE Handle = RhiState->SrvHeap->GetCPUDescriptorHandleForHeapStart();
    Handle.ptr += (SIZE_T)Index * RhiState->SrvDescriptorSize;

    return Handle;
}

static D3D12_GPU_DESCRIPTOR_HANDLE
SrvGpuHandle(uint32_t Index)
{
    D3D12_GPU_DESCRIPTOR_HANDLE Handle = RhiState->SrvHeap->GetGPUDescriptorHandleForHeapStart();
    Handle.ptr += (UINT64)Index * RhiState->SrvDescriptorSize;

    return Handle;
}

static D3D12_CPU_DESCRIPTOR_HANDLE
SamplerCpuHandle(uint32_t Index)
{
    D3D12_CPU_DESCRIPTOR_HANDLE Handle = RhiState->SamplerHeap->GetCPUDescriptorHandleForHeapStart();
    Handle.ptr += (SIZE_T)Index * RhiState->SamplerDescriptorSize;

    return Handle;
}

static D3D12_GPU_DESCRIPTOR_HANDLE
SamplerGpuHandle(uint32_t Index)
{
    D3D12_GPU_DESCRIPTOR_HANDLE Handle = RhiState->SamplerHeap->GetGPUDescriptorHandleForHeapStart();
    Handle.ptr += (UINT64)Index * RhiState->SamplerDescriptorSize;

    return Handle;
}

static uint32_t
RhiGetTextureCopyRowPitch(rhi_texture_format Format, uint32_t Width)
{
    uint64_t RowPitch = ALIGN_UP((uint64_t)TextureCopyRowBytes(Format, Width), D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
    DASSERT(RowPitch <= UINT32_MAX, "D3D12 texture copy row is too large");

    return (uint32_t)RowPitch;
}

static bool
RhiSupportsTextureFormat(rhi_texture_format Format)
{
    D3D12_FEATURE_DATA_FORMAT_SUPPORT Support{};
    Support.Format = ConvertTextureFormatIntoDxgiFormat(Format);

    return SUCCEEDED(RhiState->Dev->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &Support, sizeof(Support))) &&
           (Support.Support1 & D3D12_FORMAT_SUPPORT1_TEXTURE2D);
}

static D3D12_RESOURCE_DESC
D3D12TextureResourceDesc(uint32_t Width, uint32_t Height, uint32_t MipLevels, rhi_texture_usage Usage,
                         rhi_texture_format Format)
{
    DXGI_FORMAT ResourceFormat = ConvertTextureFormatIntoDxgiFormat(Format);

    if (IsDepthFormat(Format))
        ResourceFormat = Format == D32_Float ? DXGI_FORMAT_R32_TYPELESS : DXGI_FORMAT_R32G8X24_TYPELESS;

    D3D12_RESOURCE_FLAGS Flags = D3D12_RESOURCE_FLAG_NONE;

    if (Usage & TextureUsage_ColorTarget)
        Flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

    if (Usage & TextureUsage_DepthStencil)
        Flags |= D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    if (Usage & TextureUsage_Storage)
        Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

    D3D12_RESOURCE_DESC Desc{};
    Desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    Desc.Width = Width;
    Desc.Height = Height;
    Desc.DepthOrArraySize = 1;
    Desc.MipLevels = (UINT16)(MipLevels ? MipLevels : 1);
    Desc.Format = ResourceFormat;
    Desc.SampleDesc.Count = 1;
    Desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    Desc.Flags = Flags;

    return Desc;
}

static D3D12_RESOURCE_ALLOCATION_INFO
D3D12PlacedTextureAllocationInfo(D3D12_RESOURCE_DESC* Desc, rhi_texture_usage Usage)
{
    if (TextureHeapKind(Usage) == HeapKind_Textures) {
        Desc->Alignment = D3D12_SMALL_RESOURCE_PLACEMENT_ALIGNMENT;

        D3D12_RESOURCE_ALLOCATION_INFO Info = RhiState->Dev->GetResourceAllocationInfo(0, 1, Desc);
        if (Info.Alignment == D3D12_SMALL_RESOURCE_PLACEMENT_ALIGNMENT)
            return Info;
    }

    Desc->Alignment = 0;

    return RhiState->Dev->GetResourceAllocationInfo(0, 1, Desc);
}

static rhi_texture_data*
D3D12AllocateTexture(uint32_t Width, uint32_t Height, uint32_t MipLevels, rhi_memory_usage MemoryUsage,
                     rhi_texture_usage TextureUsage, rhi_texture_format TextureFormat)
{
    ValidateTextureDescription(Width, Height, MipLevels, MemoryUsage, TextureFormat);

#ifndef NDEBUG
    bool Supported = RhiSupportsTextureFormat(TextureFormat);
    DASSERT(Supported, "device does not support texture format");
#endif

    DASSERT(Width <= D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION && Height <= D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION,
            "D3D12 texture dimensions exceed device limits");

    rhi_texture_data* Texture = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.TexturesCount; ++i) {
        if (!(RhiState->Textures[i].Flags & D3D12Flag_Used)) {
            Texture = &RhiState->Textures[i];
            break;
        }
    }

    DASSERT(Texture, "d3d12 texture pool exhausted");

    memset(Texture, 0, sizeof(*Texture));
    Texture->Flags = D3D12Flag_Used;
    Texture->OwnsResource = true;
    Texture->Width = Width;
    Texture->Height = Height;
    Texture->MipLevels = MipLevels ? MipLevels : 1;
    Texture->Format = TextureFormat;
    Texture->Usage = TextureUsage;
    Texture->DxgiFormat = ConvertTextureFormatIntoDxgiFormat(TextureFormat);
    Texture->DxgiResourceFormat =
        D3D12TextureResourceDesc(Width, Height, MipLevels, TextureUsage, TextureFormat).Format;

    Texture->ResourceState = D3D12_RESOURCE_STATE_COMMON;
    Texture->State = TextureState_Undefined;

    if (TextureUsage & TextureUsage_ColorTarget) {
        Texture->ResourceState = D3D12_RESOURCE_STATE_RENDER_TARGET;
        Texture->State = TextureState_ColorTarget;
    } else if (TextureUsage & TextureUsage_DepthStencil) {
        Texture->ResourceState = D3D12_RESOURCE_STATE_DEPTH_WRITE;
        Texture->State = TextureState_DepthTarget;
    }

    return Texture;
}

static D3D12_CLEAR_VALUE*
D3D12TextureClearValue(rhi_texture_data* Texture, D3D12_CLEAR_VALUE* Value)
{
    if (!(Texture->Usage & (TextureUsage_ColorTarget | TextureUsage_DepthStencil)))
        return nullptr;

    *Value = D3D12_CLEAR_VALUE{};
    Value->Format = Texture->DxgiFormat;

    if (!(Texture->Usage & TextureUsage_ColorTarget))
        Value->DepthStencil.Depth = 1.0f;

    return Value;
}

static rhi_texture
RhiCreateTexture(const char* Name, uint32_t Width, uint32_t Height, uint32_t MipLevels, rhi_memory_usage MemoryUsage,
                 rhi_texture_usage TextureUsage, rhi_texture_format TextureFormat)
{
    rhi_texture_data* Texture =
        D3D12AllocateTexture(Width, Height, MipLevels, MemoryUsage, TextureUsage, TextureFormat);

    Texture->MemorySize = ChargeTextureMemory(TextureFormat, Width, Height, Texture->MipLevels);

    D3D12_HEAP_PROPERTIES HeapProps{};
    HeapProps.Type = D3D12_HEAP_TYPE_DEFAULT;
    HeapProps.CreationNodeMask = 1;
    HeapProps.VisibleNodeMask = 1;

    D3D12_RESOURCE_DESC Desc = D3D12TextureResourceDesc(Width, Height, MipLevels, TextureUsage, TextureFormat);
    D3D12_CLEAR_VALUE ClearValue{};

    D3D12_CHECK(RhiState->Dev->CreateCommittedResource(&HeapProps, D3D12_HEAP_FLAG_NONE, &Desc, Texture->ResourceState,
                                                       D3D12TextureClearValue(Texture, &ClearValue), IID_ID3D12Resource,
                                                       (void**)&Texture->Resource));

    D3D12NameObject(Texture->Resource, Name);

    return Texture;
}

static rhi_allocation_info
RhiGetTextureAllocationInfo(uint32_t Width, uint32_t Height, uint32_t MipLevels, rhi_texture_usage Usage,
                            rhi_texture_format Format)
{
    ValidateTextureDescription(Width, Height, MipLevels, MemoryUsage_GpuOnly, Format);

    D3D12_RESOURCE_DESC Desc = D3D12TextureResourceDesc(Width, Height, MipLevels, Usage, Format);
    D3D12_RESOURCE_ALLOCATION_INFO Info = D3D12PlacedTextureAllocationInfo(&Desc, Usage);

    return rhi_allocation_info{Info.SizeInBytes, Info.Alignment};
}

static rhi_heap
RhiCreateHeap(const char* Name, rhi_heap_kind Kind, uint64_t Size)
{
    ValidateHeapDescription(Kind, Size);

    rhi_heap_data* Heap = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.HeapsCount; ++i) {
        if (!(RhiState->Heaps[i].Flags & D3D12Flag_Used)) {
            Heap = &RhiState->Heaps[i];
            break;
        }
    }

    DASSERT(Heap, "d3d12 heap pool exhausted");

    *Heap = rhi_heap_data{};
    Heap->Flags = D3D12Flag_Used;
    Heap->Kind = Kind;
    Heap->Size = Size;
    MemChargeGpu(Size);

    D3D12_HEAP_DESC Desc{};
    Desc.SizeInBytes = Size;
    Desc.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
    Desc.Properties.CreationNodeMask = 1;
    Desc.Properties.VisibleNodeMask = 1;
    Desc.Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
    Desc.Flags = D3D12_HEAP_FLAG_DENY_BUFFERS | (Kind == HeapKind_RenderTargets
                                                     ? D3D12_HEAP_FLAG_DENY_NON_RT_DS_TEXTURES
                                                     : D3D12_HEAP_FLAG_DENY_RT_DS_TEXTURES);

    D3D12_CHECK(RhiState->Dev->CreateHeap(&Desc, IID_ID3D12Heap, (void**)&Heap->Heap));
    D3D12NameObject(Heap->Heap, Name);

    return Heap;
}

static rhi_texture
RhiCreatePlacedTexture(const char* Name, rhi_heap Heap, uint64_t Offset, uint32_t Width, uint32_t Height,
                       uint32_t MipLevels, rhi_texture_usage TextureUsage, rhi_texture_format TextureFormat)
{
    DASSERT(Heap && (Heap->Flags & D3D12Flag_Used), "invalid heap");

    rhi_texture_data* Texture =
        D3D12AllocateTexture(Width, Height, MipLevels, MemoryUsage_GpuOnly, TextureUsage, TextureFormat);

    D3D12_RESOURCE_DESC Desc = D3D12TextureResourceDesc(Width, Height, MipLevels, TextureUsage, TextureFormat);
    D3D12_RESOURCE_ALLOCATION_INFO Info = D3D12PlacedTextureAllocationInfo(&Desc, TextureUsage);
    ValidateTexturePlacement(Heap->Kind, Heap->Size, Offset, TextureUsage,
                             rhi_allocation_info{Info.SizeInBytes, Info.Alignment});

#ifndef NDEBUG
    for (uint32_t i = 0; i < RhiState->Limits.TexturesCount; ++i) {
        rhi_texture_data* Other = RhiState->Textures + i;
        bool Overlaps = Other->Heap == Heap &&
                        PlacementsOverlap(Offset, Info.SizeInBytes, Other->HeapOffset, Other->HeapSize);
        DASSERT(!Overlaps, "placed texture overlaps a live placed texture");
    }
#endif

    D3D12_CLEAR_VALUE ClearValue{};

    D3D12_CHECK(RhiState->Dev->CreatePlacedResource(Heap->Heap, Offset, &Desc, Texture->ResourceState,
                                                    D3D12TextureClearValue(Texture, &ClearValue), IID_ID3D12Resource,
                                                    (void**)&Texture->Resource));

    D3D12NameObject(Texture->Resource, Name);

    Texture->Heap = Heap;
    Texture->HeapOffset = Offset;
    Texture->HeapSize = Info.SizeInBytes;
    Texture->NeedsDiscard = TextureHeapKind(TextureUsage) == HeapKind_RenderTargets;
    ++Heap->Placed;

    return Texture;
}

static void
D3D12InitializePlacedTexture(rhi_cmdlist_data* Cmd, rhi_texture_data* Texture)
{
    if (!Texture->NeedsDiscard)
        return;

    Cmd->List->DiscardResource(Texture->Resource, nullptr);
    Texture->NeedsDiscard = false;
}

static void
RhiDestroyHeap(rhi_heap Heap)
{
    DASSERT(Heap && (Heap->Flags & D3D12Flag_Used) && !Heap->Placed, "destroy placed textures before their heap");

    Heap->Heap->Release();
    MemUnchargeGpu(Heap->Size);
    *Heap = rhi_heap_data{};
}

static void
RhiDestroyTexture(rhi_texture Texture)
{
    for (uint32_t i = 0; i < RhiState->Limits.SampledTextureViewsCount; ++i)
        DASSERT(RhiState->SampledTextureViews[i].Texture != Texture, "destroy texture views before their texture");

    for (uint32_t i = 0; i < RhiState->Limits.RenderTargetViewsCount; ++i)
        DASSERT(RhiState->RenderTargetViews[i].Texture != Texture, "destroy texture views before their texture");

    for (uint32_t i = 0; i < RhiState->Limits.DepthStencilViewsCount; ++i)
        DASSERT(RhiState->DepthStencilViews[i].Texture != Texture, "destroy texture views before their texture");

    if (Texture->Resource && Texture->OwnsResource)
        Texture->Resource->Release();

    if (Texture->Heap)
        --Texture->Heap->Placed;

    MemUnchargeGpu(Texture->MemorySize);
    memset(Texture, 0, sizeof(*Texture));
}

static rhi_texture_info
RhiGetTextureInfo(rhi_texture Texture)
{
    rhi_texture_info Ret{};
    Ret.Width = Texture->Width;
    Ret.Height = Texture->Height;
    Ret.Format = Texture->Format;

    return Ret;
}

static rhi_texture
RhiGetTextureFromSampled(rhi_sampled_texture_view View)
{
    return View->Texture;
}

static rhi_texture
RhiGetTextureFromRender(rhi_render_target_view View)
{
    return View->Texture;
}

static rhi_texture
RhiGetTextureFromDepth(rhi_depth_stencil_view View)
{
    return View->Texture;
}

static rhi_texture_view_data*
AllocateTextureView(rhi_texture_view_data* Views, uint32_t Count)
{
    for (uint32_t i = 0; i < Count; ++i) {
        if (!(Views[i].Flags & D3D12Flag_Used))
            return &Views[i];
    }

    return nullptr;
}

static rhi_sampled_texture_view
RhiCreateSampledTextureView(const char* Name, rhi_texture Texture, rhi_texture_format Format)
{
    rhi_texture_view_data* View = AllocateTextureView(RhiState->SampledTextureViews, RhiState->Limits.SampledTextureViewsCount);
    DASSERT(View, "d3d12 texture view pool exhausted");

    memset(View, 0, sizeof(*View));
    View->Flags = D3D12Flag_Used;
    View->Texture = Texture;
    View->Format = Format;
    View->DxgiFormat = Format == TextureFormatNone ? Texture->DxgiFormat : ConvertTextureFormatIntoDxgiFormat(Format);

    if (IsDepthFormat(Texture->Format)) {
        View->Format = R32_Float;
        View->DxgiFormat = Texture->Format == D32_Float ? DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
    }

    View->Index = (uint32_t)(View - RhiState->SampledTextureViews);
    View->Cpu = SrvCpuHandle(View->Index);
    View->Gpu = SrvGpuHandle(View->Index);

    D3D12_SHADER_RESOURCE_VIEW_DESC Desc{};
    Desc.Format = View->DxgiFormat;
    Desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    Desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    Desc.Texture2D.MipLevels = Texture->MipLevels;
    Desc.Texture2D.PlaneSlice = 0;

    RhiState->Dev->CreateShaderResourceView(Texture->Resource, &Desc, View->Cpu);

    D3D12NameObject(Texture->Resource, Name);

    return View;
}

static rhi_render_target_view
RhiCreateRenderTargetView(const char* Name, rhi_texture Texture, rhi_texture_format Format)
{
    rhi_texture_view_data* View = AllocateTextureView(RhiState->RenderTargetViews, RhiState->Limits.RenderTargetViewsCount);
    DASSERT(View, "d3d12 texture view pool exhausted");

    memset(View, 0, sizeof(*View));
    View->Flags = D3D12Flag_Used;
    View->Texture = Texture;
    View->Format = Format;
    View->DxgiFormat = Format == TextureFormatNone ? Texture->DxgiFormat : ConvertTextureFormatIntoDxgiFormat(Format);

    for (uint32_t i = 0; i < RhiState->Limits.RenderTargetViewsCount; ++i) {
        if (!(RhiState->RenderTargetViews[i].Flags & D3D12Flag_Used)) {
            View->Index = i;
            break;
        }

        if (&RhiState->RenderTargetViews[i] == View) {
            View->Index = i;
            break;
        }
    }

    View->Cpu = RtvHandle(View->Index);

    RhiState->Dev->CreateRenderTargetView(Texture->Resource, nullptr, View->Cpu);

    D3D12NameObject(Texture->Resource, Name);

    return View;
}

static rhi_depth_stencil_view
RhiCreateDepthStencilView(const char* Name, rhi_texture Texture, rhi_texture_format Format)
{
    rhi_texture_view_data* View = AllocateTextureView(RhiState->DepthStencilViews, RhiState->Limits.DepthStencilViewsCount);
    DASSERT(View, "d3d12 texture view pool exhausted");

    memset(View, 0, sizeof(*View));
    View->Flags = D3D12Flag_Used;
    View->Texture = Texture;
    View->Format = Format;
    View->DxgiFormat = Format == TextureFormatNone ? Texture->DxgiFormat : ConvertTextureFormatIntoDxgiFormat(Format);

    for (uint32_t i = 0; i < RhiState->Limits.DepthStencilViewsCount; ++i) {
        if (!(RhiState->DepthStencilViews[i].Flags & D3D12Flag_Used)) {
            View->Index = i;
            break;
        }

        if (&RhiState->DepthStencilViews[i] == View) {
            View->Index = i;
            break;
        }
    }

    View->Cpu = DsvHandle(View->Index);

    D3D12_DEPTH_STENCIL_VIEW_DESC DsvDesc{};
    DsvDesc.Format = View->DxgiFormat;
    DsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    DsvDesc.Flags = D3D12_DSV_FLAG_NONE;
    DsvDesc.Texture2D.MipSlice = 0;

    RhiState->Dev->CreateDepthStencilView(Texture->Resource, &DsvDesc, View->Cpu);

    D3D12NameObject(Texture->Resource, Name);

    return View;
}

static void
RhiDestroySampledTextureView(rhi_sampled_texture_view View)
{
    memset(View, 0, sizeof(*View));
}

static void
RhiDestroyRenderTargetView(rhi_render_target_view View)
{
    memset(View, 0, sizeof(*View));
}

static void
RhiDestroyDepthStencilView(rhi_depth_stencil_view View)
{
    memset(View, 0, sizeof(*View));
}

static void
RhiCmdTransitionTexture(rhi_cmdlist Cmd, rhi_texture Texture, rhi_texture_state NewState)
{
    D3D12InitializePlacedTexture(Cmd, Texture);

    D3D12_RESOURCE_STATES Target = ConvertTextureStateIntoD3D12State(NewState);
    if (Target == Texture->ResourceState) {
        Texture->State = NewState;
        return;
    }

    D3D12ResourceBarrier(Cmd->List, Texture->Resource, Texture->ResourceState, Target);
    Texture->ResourceState = Target;
    Texture->State = NewState;
}

static D3D12_PLACED_SUBRESOURCE_FOOTPRINT
D3D12TextureCopyFootprint(rhi_texture Texture, uint32_t MipLevel)
{
    DASSERT(Texture && Texture->Resource && MipLevel < Texture->MipLevels, "invalid D3D12 texture copy mip");

    TextureCopyBlockBytes(Texture->Format);

    D3D12_RESOURCE_DESC Desc = Texture->Resource->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT Footprint{};
    RhiState->Dev->GetCopyableFootprints(&Desc, MipLevel, 1, 0, &Footprint, nullptr, nullptr, nullptr);

    uint32_t RowPitch = RhiGetTextureCopyRowPitch(Texture->Format, MAX(1u, Texture->Width >> MipLevel));
    DASSERT(Footprint.Footprint.RowPitch == RowPitch, "unexpected D3D12 texture copy pitch");

    return Footprint;
}

static void
RhiCmdCopyTextureRegions(rhi_cmdlist Cmd, rhi_texture Dst, rhi_buffer Src, rhi_texture_copy_region* Regions,
                         uint32_t RegionCount)
{
    if (!RegionCount)
        return;

    DASSERT(Regions && Cmd && Dst && Dst->Resource && Src && Src->Resource, "invalid texture upload resources");
    DASSERT((Dst->Usage & TextureUsage_TransferDst) && (Src->Usage & BufferUsage_CopySrc),
            "texture upload requires transfer usage");

    DASSERT(Dst->ResourceState == D3D12_RESOURCE_STATE_COPY_DEST, "texture upload requires TransferDst state");

    D3D12EnsureBufferState(Cmd, Src, BufferState_CopySrc);

    for (uint32_t Index = 0; Index < RegionCount; ++Index) {
        rhi_texture_copy_region* Region = Regions + Index;
        ValidateTextureCopyRegion(Dst->Format, Dst->Width, Dst->Height, Dst->MipLevels, Region);

        uint32_t Pitch =
            Region->SrcRowPitch ? Region->SrcRowPitch : RhiGetTextureCopyRowPitch(Dst->Format, Region->Width);

        ValidateTextureBufferCopy(Dst->Format, Region->Width, Region->Height, Pitch, Region->SrcOffset, Src->Size,
                                  D3D12_TEXTURE_DATA_PITCH_ALIGNMENT, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);

        D3D12_TEXTURE_COPY_LOCATION DstLoc{};
        DstLoc.pResource = Dst->Resource;
        DstLoc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        DstLoc.SubresourceIndex = Region->MipLevel;

        D3D12_TEXTURE_COPY_LOCATION SrcLoc{};
        SrcLoc.pResource = Src->Resource;
        SrcLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;

        if (IsDepthFormat(Dst->Format))
            SrcLoc.PlacedFootprint = D3D12TextureCopyFootprint(Dst, Region->MipLevel);

        SrcLoc.PlacedFootprint.Offset = Region->SrcOffset;

        if (!IsDepthFormat(Dst->Format))
            SrcLoc.PlacedFootprint.Footprint.Format = Dst->DxgiFormat;

        SrcLoc.PlacedFootprint.Footprint.Width =
            IsBlockCompressed(Dst->Format) ? ALIGN_UP(Region->Width, 4u) : Region->Width;

        SrcLoc.PlacedFootprint.Footprint.Height =
            IsBlockCompressed(Dst->Format) ? ALIGN_UP(Region->Height, 4u) : Region->Height;

        SrcLoc.PlacedFootprint.Footprint.Depth = 1;
        SrcLoc.PlacedFootprint.Footprint.RowPitch = Pitch;
        Cmd->List->CopyTextureRegion(&DstLoc, Region->X, Region->Y, 0, &SrcLoc, nullptr);
    }
}

static void
RhiCmdCopyTexture(rhi_cmdlist Cmd, rhi_texture Dst, uint32_t MipLevel, rhi_buffer Src, uint32_t SrcOffset,
                  uint32_t SrcRowPitch)
{
    DASSERT(Dst && MipLevel < Dst->MipLevels);

    rhi_texture_copy_region Region{
        MipLevel, 0, 0, MAX(1u, Dst->Width >> MipLevel), MAX(1u, Dst->Height >> MipLevel), SrcOffset, SrcRowPitch};

    RhiCmdCopyTextureRegions(Cmd, Dst, Src, &Region, 1);
}

static void
RhiCmdCopyTextureRegion(rhi_cmdlist Cmd, rhi_texture Dst, rhi_texture Src, rhi_texture_rect_copy* Copy)
{
    DASSERT(Cmd && !Cmd->InPass && Dst && Dst->Resource && Src && Src->Resource && Dst != Src);
    DASSERT((Dst->Usage & TextureUsage_TransferDst) && (Src->Usage & TextureUsage_TransferSrc));
    DASSERT(Dst->ResourceState == D3D12_RESOURCE_STATE_COPY_DEST && Src->ResourceState == D3D12_RESOURCE_STATE_COPY_SOURCE);
    ValidateTextureRegionCopy(Dst->Format, Dst->Width, Dst->Height, Src->Format, Src->Width, Src->Height, Copy);

    D3D12_TEXTURE_COPY_LOCATION Source{};
    Source.pResource = Src->Resource;
    Source.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;

    D3D12_TEXTURE_COPY_LOCATION Destination{};
    Destination.pResource = Dst->Resource;
    Destination.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;

    D3D12_BOX Region{Copy->SrcX, Copy->SrcY, 0, Copy->SrcX + Copy->Width, Copy->SrcY + Copy->Height, 1};
    Cmd->List->CopyTextureRegion(&Destination, Copy->DstX, Copy->DstY, 0, &Source, &Region);
}

static void
RhiCmdCopyTexture(rhi_cmdlist Cmd, rhi_texture Dst, rhi_texture Src)
{
    DASSERT(Cmd && Dst && Dst->Resource && Src && Src->Resource && Dst != Src, "invalid texture copy resources");
    DASSERT((Dst->Usage & TextureUsage_TransferDst) && (Src->Usage & TextureUsage_TransferSrc),
            "texture copy requires transfer usage");

    DASSERT(Dst->ResourceState == D3D12_RESOURCE_STATE_COPY_DEST && Src->ResourceState == D3D12_RESOURCE_STATE_COPY_SOURCE,
            "texture copy requires transfer states");

    ValidateTextureCopy(Dst->Format, Dst->Width, Dst->Height, Dst->MipLevels, Src->Format, Src->Width, Src->Height,
                        Src->MipLevels);

    Cmd->List->CopyResource(Dst->Resource, Src->Resource);
}

static void
RhiCmdCopyTextureToBuffer(rhi_cmdlist Cmd, rhi_texture Src, uint32_t MipLevel, rhi_buffer Dst, uint32_t DstOffset)
{
    DASSERT(Cmd && Src && Src->Resource && Dst && Dst->Resource, "invalid texture readback resources");
    DASSERT((Src->Usage & TextureUsage_TransferSrc) && (Dst->Usage & BufferUsage_CopyDst),
            "texture readback requires transfer usage");

    DASSERT(Src->ResourceState == D3D12_RESOURCE_STATE_COPY_SOURCE, "texture readback requires TransferSrc state");

    D3D12_PLACED_SUBRESOURCE_FOOTPRINT Footprint = D3D12TextureCopyFootprint(Src, MipLevel);
    ValidateTextureBufferCopy(Src->Format, MAX(1u, Src->Width >> MipLevel), MAX(1u, Src->Height >> MipLevel),
                              Footprint.Footprint.RowPitch, DstOffset, Dst->Size, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT,
                              D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);

    D3D12EnsureBufferState(Cmd, Dst, BufferState_CopyDst);
    Footprint.Offset = DstOffset;

    D3D12_TEXTURE_COPY_LOCATION SrcLoc{};
    SrcLoc.pResource = Src->Resource;
    SrcLoc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    SrcLoc.SubresourceIndex = MipLevel;

    D3D12_TEXTURE_COPY_LOCATION DstLoc{};
    DstLoc.pResource = Dst->Resource;
    DstLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    DstLoc.PlacedFootprint = Footprint;
    Cmd->List->CopyTextureRegion(&DstLoc, 0, 0, 0, &SrcLoc, nullptr);
}

static void
RhiCmdCopyTextureToBuffer(rhi_cmdlist Cmd, rhi_texture Src, rhi_buffer Dst, uint32_t DstOffset)
{
    RhiCmdCopyTextureToBuffer(Cmd, Src, 0, Dst, DstOffset);
}
