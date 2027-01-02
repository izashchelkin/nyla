#define D3D12_CHECK(expr)                                                     \
    do {                                                                      \
        HRESULT _hr = (expr);                                                 \
        if (FAILED(_hr)) {                                                    \
            LOG("D3D12_CHECK failed: %s -> 0x%08x", #expr, (uint32_t)_hr);    \
            ASSERT_ALWAYS(false, #expr " failed with 0x%08x", (uint32_t)_hr); \
        }                                                                     \
    } while (0)

static uint32_t
CbvOffset(uint64_t Size)
{
    return (uint32_t)ALIGN_UP(Size, D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT);
}

static d3d12_device_queue*
GetDeviceQueue(rhi_queue_type Type)
{
    (void)Type;

    return &RhiState->GraphicsQueue;
}

static DXGI_FORMAT
ConvertTextureFormatIntoDxgiFormat(rhi_texture_format Format)
{
    switch (Format) {
    case TextureFormatNone: {
        return DXGI_FORMAT_UNKNOWN;
    } break;

    case R8_UNORM: {
        return DXGI_FORMAT_R8_UNORM;
    } break;

    case R16_Float: {
        return DXGI_FORMAT_R16_FLOAT;
    } break;

    case R16G16_Float: {
        return DXGI_FORMAT_R16G16_FLOAT;
    } break;

    case R16G16B16A16_Float: {
        return DXGI_FORMAT_R16G16B16A16_FLOAT;
    } break;

    case R32_Float: {
        return DXGI_FORMAT_R32_FLOAT;
    } break;

    case R32G32B32A32_Float: {
        return DXGI_FORMAT_R32G32B32A32_FLOAT;
    } break;

    case R8G8B8A8_UNORM: {
        return DXGI_FORMAT_R8G8B8A8_UNORM;
    } break;

    case R8G8B8A8_sRGB: {
        return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    } break;

    case B8G8R8A8_UNORM: {
        return DXGI_FORMAT_B8G8R8A8_UNORM;
    } break;

    case B8G8R8A8_sRGB: {
        return DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    } break;

    case BC1_RGBA_UNORM: {
        return DXGI_FORMAT_BC1_UNORM;
    } break;

    case BC1_RGBA_sRGB: {
        return DXGI_FORMAT_BC1_UNORM_SRGB;
    } break;

    case BC3_UNORM: {
        return DXGI_FORMAT_BC3_UNORM;
    } break;

    case BC3_sRGB: {
        return DXGI_FORMAT_BC3_UNORM_SRGB;
    } break;

    case BC4_UNORM: {
        return DXGI_FORMAT_BC4_UNORM;
    } break;

    case BC5_UNORM: {
        return DXGI_FORMAT_BC5_UNORM;
    } break;

    case D32_Float: {
        return DXGI_FORMAT_D32_FLOAT;
    } break;

    case D32_Float_S8_UINT: {
        return DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
    } break;
    }

    DASSERT(false, "unhandled texture format %d", (int)Format);

    return DXGI_FORMAT_UNKNOWN;
}

static rhi_texture_format
ConvertDxgiFormatIntoTextureFormat(DXGI_FORMAT Format)
{
    switch (Format) {
    case DXGI_FORMAT_R8_UNORM: {
        return R8_UNORM;
    } break;

    case DXGI_FORMAT_R16_FLOAT: {
        return R16_Float;
    } break;

    case DXGI_FORMAT_R16G16_FLOAT: {
        return R16G16_Float;
    } break;

    case DXGI_FORMAT_R16G16B16A16_FLOAT: {
        return R16G16B16A16_Float;
    } break;

    case DXGI_FORMAT_R32_FLOAT: {
        return R32_Float;
    } break;

    case DXGI_FORMAT_R32G32B32A32_FLOAT: {
        return R32G32B32A32_Float;
    } break;

    case DXGI_FORMAT_R8G8B8A8_UNORM: {
        return R8G8B8A8_UNORM;
    } break;

    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: {
        return R8G8B8A8_sRGB;
    } break;

    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: {
        return B8G8R8A8_sRGB;
    } break;

    case DXGI_FORMAT_B8G8R8A8_UNORM: {
        return B8G8R8A8_sRGB;
    } break;

    case DXGI_FORMAT_BC1_UNORM: {
        return BC1_RGBA_UNORM;
    } break;

    case DXGI_FORMAT_BC1_UNORM_SRGB: {
        return BC1_RGBA_sRGB;
    } break;

    case DXGI_FORMAT_BC3_UNORM: {
        return BC3_UNORM;
    } break;

    case DXGI_FORMAT_BC3_UNORM_SRGB: {
        return BC3_sRGB;
    } break;

    case DXGI_FORMAT_BC4_UNORM: {
        return BC4_UNORM;
    } break;

    case DXGI_FORMAT_BC5_UNORM: {
        return BC5_UNORM;
    } break;

    case DXGI_FORMAT_D32_FLOAT: {
        return D32_Float;
    } break;

    case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: {
        return D32_Float_S8_UINT;
    } break;
    }

    DASSERT(false, "unhandled dxgi format %d", (int)Format);

    return TextureFormatNone;
}

static DXGI_FORMAT
ConvertVertexFormatIntoDxgiFormat(rhi_vertex_format Format)
{
    switch (Format) {
    case R32G32B32A32Float: {
        return DXGI_FORMAT_R32G32B32A32_FLOAT;
    } break;

    case R32G32B32Float: {
        return DXGI_FORMAT_R32G32B32_FLOAT;
    } break;

    case R32G32Float: {
        return DXGI_FORMAT_R32G32_FLOAT;
    } break;

    case R32G32B32A32Uint: {
        return DXGI_FORMAT_R32G32B32A32_UINT;
    } break;

    case R32G32B32Uint: {
        return DXGI_FORMAT_R32G32B32_UINT;
    } break;

    case R32Uint: {
        return DXGI_FORMAT_R32_UINT;
    } break;
    }

    DASSERT(false, "unhandled vertex format %d", (int)Format);

    return DXGI_FORMAT_UNKNOWN;
}

static uint32_t
DxgiVertexFormatSize(rhi_vertex_format Format)
{
    switch (Format) {
    case R32G32Float: {
        return 8;
    } break;

    case R32G32B32Float: {
        return 12;
    } break;

    case R32G32B32A32Float: {
        return 16;
    } break;

    case R32G32B32A32Uint: {
        return 16;
    } break;

    case R32G32B32Uint: {
        return 12;
    } break;

    case R32Uint: {
        return 4;
    } break;
    }

    DASSERT(false);

    return 0;
}

static D3D12_RESOURCE_STATES
ConvertTextureStateIntoD3D12State(rhi_texture_state State)
{
    switch (State) {
    case TextureState_Undefined: {
        return D3D12_RESOURCE_STATE_COMMON;
    } break;

    case TextureState_ColorTarget: {
        return D3D12_RESOURCE_STATE_RENDER_TARGET;
    } break;

    case TextureState_DepthTarget: {
        return D3D12_RESOURCE_STATE_DEPTH_WRITE;
    } break;

    case TextureState_ShaderRead: {
        return D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE;
    } break;

    case TextureState_Present: {
        return D3D12_RESOURCE_STATE_PRESENT;
    } break;

    case TextureState_TransferSrc: {
        return D3D12_RESOURCE_STATE_COPY_SOURCE;
    } break;

    case TextureState_TransferDst: {
        return D3D12_RESOURCE_STATE_COPY_DEST;
    } break;

    case TextureState_External: {
        return D3D12_RESOURCE_STATE_COMMON;
    } break;
    }

    DASSERT(false);

    return D3D12_RESOURCE_STATE_COMMON;
}

static D3D12_RESOURCE_STATES
ConvertBufferStateIntoD3D12State(rhi_buffer_state State)
{
    switch (State) {
    case BufferState_Undefined: {
        return D3D12_RESOURCE_STATE_COMMON;
    } break;

    case BufferState_CopySrc: {
        return D3D12_RESOURCE_STATE_COPY_SOURCE;
    } break;

    case BufferState_CopyDst: {
        return D3D12_RESOURCE_STATE_COPY_DEST;
    } break;

    case BufferState_ShaderRead: {
        return D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER | D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE;
    } break;

    case BufferState_ShaderWrite: {
        return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    } break;

    case BufferState_Vertex: {
        return D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;
    } break;

    case BufferState_Index: {
        return D3D12_RESOURCE_STATE_INDEX_BUFFER;
    } break;

    case BufferState_Indirect: {
        return D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT;
    } break;

    case BufferState_AccelerationStructureInput: {
        return D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    } break;

    case BufferState_AccelerationStructure: {
        return D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
    } break;

    case BufferState_AccelerationStructureScratch: {
        return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    } break;
    }

    DASSERT(false);

    return D3D12_RESOURCE_STATE_COMMON;
}

static bool
BufferNeedsBarrier(rhi_buffer_data* Buffer)
{
    return Buffer->MemoryUsage == MemoryUsage_GpuOnly;
}

#if RHI_NAMES
static void
D3D12NameObject(ID3D12Object* Object, const char* Name)
{
    if (Object && Name && Name[0]) {
        wchar_t Wide[128]{};

        for (uint32_t i = 0; i < COUNT(Wide) - 1 && Name[i]; ++i) {
            Wide[i] = (wchar_t)(unsigned char)Name[i];
        }

        Object->SetName(Wide);
    }
}
#else
#define D3D12NameObject(object, name) ((void)0)
#endif

static void
D3D12ResourceBarrier(ID3D12GraphicsCommandList* List, ID3D12Resource* Resource, D3D12_RESOURCE_STATES Before,
                     D3D12_RESOURCE_STATES After)
{
    if (Before == After)
        return;

    D3D12_RESOURCE_BARRIER Barrier{};
    Barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    Barrier.Transition.pResource = Resource;
    Barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    Barrier.Transition.StateBefore = Before;
    Barrier.Transition.StateAfter = After;
    List->ResourceBarrier(1, &Barrier);
}

static void
D3D12EnsureBufferState(rhi_cmdlist Cmd, rhi_buffer Buffer, rhi_buffer_state NewState)
{
    DASSERT(!(Buffer->Usage & BufferUsage_AccelerationStructure) || NewState == BufferState_AccelerationStructure);

    if (!BufferNeedsBarrier(Buffer))
        return;

    D3D12_RESOURCE_STATES Target = ConvertBufferStateIntoD3D12State(NewState);
    if (Target == Buffer->ResourceState)
        return;

    D3D12ResourceBarrier(Cmd->List, Buffer->Resource, Buffer->ResourceState, Target);
    Buffer->ResourceState = Target;
    Buffer->State = NewState;
}

static uint64_t
D3D12SubmitSignal(d3d12_device_queue* Queue)
{
    uint64_t Value = ++Queue->FenceValue;
    D3D12_CHECK(Queue->Queue->Signal(Queue->Fence, Value));

    return Value;
}

static void
D3D12WaitForValue(d3d12_device_queue* Queue, uint64_t Value)
{
    if (Value == 0)
        return;

    if (Queue->Fence->GetCompletedValue() < Value) {
        D3D12_CHECK(Queue->Fence->SetEventOnCompletion(Value, Queue->FenceEvent));
        ASSERT_ALWAYS(WaitForSingleObject(Queue->FenceEvent, INFINITE) == WAIT_OBJECT_0, "D3D12 fence wait failed");
    }
}

static void
RhiWaitCmdList(rhi_cmdlist Cmd)
{
    DASSERT(!(RhiState->Flags & State_FrameRecording), "submit commands before waiting for readback or destruction");
    DASSERT(Cmd && (Cmd->Flags & D3D12Flag_Used), "invalid command list");

    D3D12WaitForValue(GetDeviceQueue(Cmd->QueueType), Cmd->CompletionValue);
}

static rhi_buffer
RhiCreateBuffer(const char* Name, uint64_t Size, rhi_buffer_usage Usage, rhi_memory_usage MemoryUsage)
{
    DASSERT(Size && MemoryUsage != MemoryUsage_Unknown);
    DASSERT(!(Usage &
              (BufferUsage_Storage | BufferUsage_AccelerationStructure | BufferUsage_AccelerationStructureScratch)) ||
            MemoryUsage == MemoryUsage_GpuOnly);

    rhi_buffer_data* Buffer = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.BuffersCount; ++i) {
        if (!(RhiState->Buffers[i].Flags & D3D12Flag_Used)) {
            Buffer = &RhiState->Buffers[i];
            break;
        }
    }

    DASSERT(Buffer, "d3d12 buffer pool exhausted");

    memset(Buffer, 0, sizeof(*Buffer));
    Buffer->Flags = D3D12Flag_Used;
    Buffer->Size = Size;
    MemChargeGpu(Size);
    Buffer->Usage = Usage;
    Buffer->MemoryUsage = MemoryUsage;
    Buffer->State = BufferState_Undefined;
    Buffer->ResourceState = D3D12_RESOURCE_STATE_COMMON;

    D3D12_HEAP_TYPE HeapType = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_STATES InitialState = D3D12_RESOURCE_STATE_COMMON;

    if (MemoryUsage == MemoryUsage_CpuToGpu || MemoryUsage == MemoryUsage_CpuToGpuCached) {
        HeapType = D3D12_HEAP_TYPE_UPLOAD;
        InitialState = D3D12_RESOURCE_STATE_GENERIC_READ;
    } else if (MemoryUsage == MemoryUsage_GpuToCpu) {
        HeapType = D3D12_HEAP_TYPE_READBACK;
        InitialState = D3D12_RESOURCE_STATE_COPY_DEST;
    }

    D3D12_HEAP_PROPERTIES HeapProps{};
    HeapProps.Type = HeapType;
    HeapProps.CreationNodeMask = 1;
    HeapProps.VisibleNodeMask = 1;

    if (MemoryUsage == MemoryUsage_CpuToGpuCached) {
        HeapProps.Type = D3D12_HEAP_TYPE_CUSTOM;
        HeapProps.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_WRITE_BACK;
        HeapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_L0;
    }

    D3D12_RESOURCE_DESC Desc{};
    Desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    Desc.Width = Size;
    Desc.Height = 1;
    Desc.DepthOrArraySize = 1;
    Desc.MipLevels = 1;
    Desc.Format = DXGI_FORMAT_UNKNOWN;
    Desc.SampleDesc.Count = 1;
    Desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    if (Usage & (BufferUsage_Storage | BufferUsage_AccelerationStructure | BufferUsage_AccelerationStructureScratch))
        Desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

    if (Usage & BufferUsage_AccelerationStructure) {
        InitialState = D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
        Buffer->State = BufferState_AccelerationStructure;
    }

    D3D12_CHECK(RhiState->Dev->CreateCommittedResource(&HeapProps, D3D12_HEAP_FLAG_NONE, &Desc, InitialState, nullptr,
                                                       IID_ID3D12Resource, (void**)&Buffer->Resource));

    Buffer->GpuAddress = Buffer->Resource->GetGPUVirtualAddress();
    Buffer->ResourceState = InitialState;

    D3D12NameObject(Buffer->Resource, Name);

    return Buffer;
}

static void
RhiDestroyBuffer(rhi_buffer Buffer)
{
    if (Buffer->Mapped)
        Buffer->Resource->Unmap(0, nullptr);

    if (Buffer->Resource)
        Buffer->Resource->Release();

    MemUnchargeGpu(Buffer->Size);
    memset(Buffer, 0, sizeof(*Buffer));
}

static uint64_t
RhiGetBufferSize(rhi_buffer Buffer)
{
    return Buffer->Size;
}

static uint8_t*
RhiMapBuffer(rhi_buffer Buffer)
{
    DASSERT(Buffer->MemoryUsage != MemoryUsage_GpuOnly, "GPU-only buffer cannot be mapped");

    if (!Buffer->Mapped) {
        D3D12_RANGE ReadRange{};

        if (Buffer->MemoryUsage == MemoryUsage_GpuToCpu || Buffer->MemoryUsage == MemoryUsage_CpuToGpuCached)
            ReadRange.End = (SIZE_T)Buffer->Size;

        void* Mapped = nullptr;
        D3D12_CHECK(Buffer->Resource->Map(0, &ReadRange, &Mapped));
        Buffer->Mapped = (uint8_t*)Mapped;
    }

    return Buffer->Mapped;
}

static void
RhiUnmapBuffer(rhi_buffer Buffer)
{
    if (Buffer->Mapped) {
        D3D12_RANGE WrittenRange{};

        if (Buffer->MemoryUsage == MemoryUsage_CpuToGpu || Buffer->MemoryUsage == MemoryUsage_CpuToGpuCached)
            WrittenRange.End = (SIZE_T)Buffer->Size;

        Buffer->Resource->Unmap(0, &WrittenRange);
        Buffer->Mapped = nullptr;
    }
}

static void
RhiCmdCopyBuffer(rhi_cmdlist Cmd, rhi_buffer Dst, uint32_t DstOffset, rhi_buffer Src, uint32_t SrcOffset, uint32_t Size)
{
    DASSERT(!Cmd->InPass && (Dst->Usage & BufferUsage_CopyDst) && (Src->Usage & BufferUsage_CopySrc));
    DASSERT((uint64_t)DstOffset + Size <= Dst->Size && (uint64_t)SrcOffset + Size <= Src->Size);

    D3D12EnsureBufferState(Cmd, Dst, BufferState_CopyDst);
    D3D12EnsureBufferState(Cmd, Src, BufferState_CopySrc);

    Cmd->List->CopyBufferRegion(Dst->Resource, DstOffset, Src->Resource, SrcOffset, Size);
}

static void
RhiCmdTransitionBuffer(rhi_cmdlist Cmd, rhi_buffer Buffer, rhi_buffer_state NewState)
{
    if (Buffer->State == NewState)
        return;

    D3D12EnsureBufferState(Cmd, Buffer, NewState);

    Buffer->State = NewState;
}

static void
RhiCmdUavBarrierBuffer(rhi_cmdlist Cmd, rhi_buffer Buffer)
{
    D3D12_RESOURCE_BARRIER Barrier{};
    Barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    Barrier.UAV.pResource = Buffer->Resource;
    Cmd->List->ResourceBarrier(1, &Barrier);
}

static void
RhiBufferMarkWritten(rhi_buffer Buffer, uint32_t Offset, uint32_t Size)
{
    if (Buffer->Flags & D3D12Flag_Dirty) {
        Buffer->DirtyBegin = MIN(Buffer->DirtyBegin, Offset);
        Buffer->DirtyEnd = MAX(Buffer->DirtyEnd, (uint64_t)Offset + Size);
    } else {
        Buffer->Flags |= D3D12Flag_Dirty;
        Buffer->DirtyBegin = Offset;
        Buffer->DirtyEnd = (uint64_t)Offset + Size;
    }
}

static uint32_t
RhiGetConstantBufferOffsetAlignment()
{
    return D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT;
}

static uint32_t
RhiGetOptimalBufferCopyOffsetAlignment()
{
    return D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;
}
