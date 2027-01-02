#define RHI_MAX_COMPUTE_BUFFERS 4
#define RHI_MAX_RAYTRACING_GEOMETRIES 64
#define RHI_MAX_ACCELERATION_STRUCTURES 128

#define RHI_MAX_RENDER_TARGETS 8
#define RHI_MAX_PRESENT_RECTS 16

#define RHI_HEAP_ALIGNMENT (64u << 10)
#define RHI_MAX_TEXTURE_SIZE 16384

#if !defined(RHI_VALIDATIONS)
#if defined(NDEBUG)
#define RHI_VALIDATIONS 0
#else
#define RHI_VALIDATIONS 1
#endif
#endif

#if !defined(RHI_NAMES)
#define RHI_NAMES 1
#endif

enum rhi_buffer_usage
{
    BufferUsage_Vertex = 1 << 0,
    BufferUsage_Index = 1 << 1,
    BufferUsage_Uniform = 1 << 2,
    BufferUsage_CopySrc = 1 << 3,
    BufferUsage_CopyDst = 1 << 4,
    BufferUsage_Storage = 1 << 5,
    BufferUsage_AccelerationStructureInput = 1 << 6,
    BufferUsage_AccelerationStructure = 1 << 7,
    BufferUsage_AccelerationStructureScratch = 1 << 8,
};

enum rhi_memory_usage
{
    MemoryUsage_Unknown = 0,
    MemoryUsage_GpuOnly,
    MemoryUsage_CpuToGpu,
    MemoryUsage_GpuToCpu,
    MemoryUsage_CpuToGpuCached
};

enum rhi_buffer_state
{
    BufferState_Undefined = 0,
    BufferState_CopySrc,
    BufferState_CopyDst,
    BufferState_ShaderRead,
    BufferState_ShaderWrite,
    BufferState_Vertex,
    BufferState_Index,
    BufferState_Indirect,
    BufferState_AccelerationStructureInput,
    BufferState_AccelerationStructure,
    BufferState_AccelerationStructureScratch,
};

enum rhi_queue_type
{
    QueueType_Graphics,
    QueueType_Transfer
};

enum rhi_vertex_format
{
    R32G32B32A32Float,
    R32G32B32Float,
    R32G32Float,
    R32G32B32A32Uint,
    R32G32B32Uint,
    R32Uint,
};

enum rhi_input_rate
{
    PerVertex,
    PerInstance
};

enum rhi_filter
{
    FilterLinear,
    FilterNearest,
};

enum rhi_sampler_address_mode
{
    AddressRepeat,
    AddressClampToEdge,
};

enum rhi_shader_stage : uint32_t
{
    Shader_Vertex = 1 << 0,
    Shader_Pixel = 1 << 1,
    Shader_Compute = 1 << 2,
};

enum rhi_texture_format
{
    TextureFormatNone = 0,

    R8_UNORM,
    R16_Float,
    R16G16_Float,
    R16G16B16A16_Float,
    R32_Float,
    R32G32B32A32_Float,

    R8G8B8A8_UNORM,
    R8G8B8A8_sRGB,
    B8G8R8A8_UNORM,
    B8G8R8A8_sRGB,

    BC1_RGBA_UNORM,
    BC1_RGBA_sRGB,
    BC3_UNORM,
    BC3_sRGB,
    BC4_UNORM,
    BC5_UNORM,

    D32_Float,
    D32_Float_S8_UINT,
};

struct rhi_texture_copy_region
{
    uint32_t MipLevel;
    uint32_t X;
    uint32_t Y;
    uint32_t Width;
    uint32_t Height;
    uint32_t SrcOffset;
    uint32_t SrcRowPitch;
};

struct rhi_texture_rect_copy
{
    uint32_t SrcX;
    uint32_t SrcY;
    uint32_t DstX;
    uint32_t DstY;
    uint32_t Width;
    uint32_t Height;
};

enum rhi_texture_usage
{
    TextureUsage_None = 0,

    TextureUsage_ShaderSampled = 1 << 0,
    TextureUsage_ColorTarget = 1 << 1,
    TextureUsage_DepthStencil = 1 << 2,
    TextureUsage_TransferSrc = 1 << 3,
    TextureUsage_TransferDst = 1 << 4,
    TextureUsage_Storage = 1 << 5,
    TextureUsage_Present = 1 << 6,
};

enum rhi_texture_state
{
    TextureState_Undefined,
    TextureState_ColorTarget,
    TextureState_DepthTarget,
    TextureState_ShaderRead,
    TextureState_Present,
    TextureState_TransferSrc,
    TextureState_TransferDst,
    TextureState_External,
};

enum rhi_heap_kind
{
    HeapKind_Textures,
    HeapKind_RenderTargets,
};

struct rhi_allocation_info
{
    uint64_t Size;
    uint64_t Alignment;
};

enum rhi_pass_flags
{
    Pass_ClearColor = 1 << 0,
    Pass_ClearDepth = 1 << 1,
};

enum rhi_state_flags
{
    State_FrameRecording = 1 << 0,
    State_SwapchainUsable = 1 << 1,
    State_RecreateSwapchain = 1 << 2,
    State_SamplerAnisotropy = 1 << 3,
    State_DualSourceBlend = 1 << 4,
    State_LogInitialized = 1 << 5,
};

enum rhi_capability_flags
{
    Capability_Compute = 1 << 0,
    Capability_RayQuery = 1 << 1,
    Capability_ExportTexture = 1 << 2,
};

struct rhi_capabilities
{
    uint32_t Flags;
};

enum rhi_raytracing_instance_flags
{
    RaytracingInstance_DisableTriangleCull = 1 << 0,
    RaytracingInstance_FrontCounterclockwise = 1 << 1,
    RaytracingInstance_ForceOpaque = 1 << 2,
    RaytracingInstance_ForceNonOpaque = 1 << 3,
};

struct rhi_limits
{
    uint32_t CmdListsCount;
    uint32_t BuffersCount;
    uint32_t ConstantBufferViewsCount;
    uint32_t TexturesCount;
    uint32_t DepthStencilViewsCount;
    uint32_t RenderTargetViewsCount;
    uint32_t SampledTextureViewsCount;
    uint32_t SamplersCount;
    uint32_t ShadersCount;
    uint32_t GraphicsPipelinesCount;
    uint32_t ComputePipelinesCount;
    uint32_t AccelerationStructuresCount;
    uint32_t HeapsCount;

    uint32_t MaxDrawCount;
    uint32_t MaxPassCount;

    uint32_t FrameConstantSize;
    uint32_t PassConstantSize;
    uint32_t DrawConstantSize;
};

struct rhi_init_desc
{
    rhi_limits Limits;
    bool       EnableRayTracing;
    bool       DirectOutputOnly;
    bool       PreserveOutput;
};

struct rhi_rect
{
    uint32_t X;
    uint32_t Y;
    uint32_t Width;
    uint32_t Height;
};

struct rhi_vertex_binding_desc
{
    uint32_t       Binding;
    uint32_t       Stride;
    rhi_input_rate InputRate;
};

struct rhi_vertex_attribute_desc
{
    uint32_t          Binding;
    byteview          Semantic;
    rhi_vertex_format Format;
    uint32_t          Offset;
};

enum rhi_pipeline_flags
{
    Pipeline_DepthWrite = 1 << 0,
    Pipeline_DepthTest = 1 << 1,
    Pipeline_CullFront = 1 << 2,
    Pipeline_CullBack = 1 << 3,
    Pipeline_CW = 1 << 4,
    Pipeline_CCW = 1 << 5,

    Pipeline_NoBlend = 1 << 6,
    Pipeline_DualSourceBlend = 1 << 7,
};

struct rhi_texture_info
{
    uint32_t           Width;
    uint32_t           Height;
    rhi_texture_format Format;
};

struct rhi_timing
{
    uint64_t VsyncAt;
    uint64_t RefreshNs;
    uint64_t GpuFrameNs;
    uint64_t PresentWaitUs;
    bool     VsyncDisplayed;
    bool     VariableRefresh;
    uint64_t Submitted;
    uint64_t QueuedAt;
    uint64_t SubmitAt;
    uint64_t SubmitWaitUs;
    uint64_t DisplayedFrame;
    uint64_t DisplayedAt;
    uint32_t DisplayLag;
};

#define RHI_LATENCY_LOW (1u << 0)
#define RHI_LATENCY_STARTED (1u << 1)
#define RHI_LATENCY_TARGETED (1u << 2)

struct rhi_latency_info
{
    uint64_t VsyncAt;
    uint64_t DeadlineAt;
    uint64_t LeadUs;
    uint64_t WakeUs;
    uint64_t CpuUs;
    uint64_t GpuUs;
    uint64_t MarginUs;
    uint64_t Checked;
    uint64_t Missed;
    uint64_t MissedFrame;
    bool     Synced;
};

#define RHI_LATENCY_TARGETS 8

struct rhi_latency_target
{
    uint64_t Frame;
    uint64_t VsyncAt;
    uint64_t SubmitAt;
};

struct rhi_latency
{
    uint32_t           Flags;
    rhi_latency_info   Info;
    uint64_t           RefreshNs;
    uint64_t           ExtraUs;
    uint64_t           TargetAt;
    uint64_t           StartAt;
    uint64_t           LastVsync;
    uint64_t           AfterVsync;
    rhi_latency_target Targets[RHI_LATENCY_TARGETS];
    uint64_t           SeenFrame;
    uint64_t           Processed;
};
