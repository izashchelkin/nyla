#define RHI_PRESENT_STATE TextureState_Present
#define RHI_SCALED_OUTPUT 1

enum metal_flags
{
    MetalFlag_Used = 1 << 0,
    MetalFlag_FencePending = 1 << 1,
};

struct rhi_buffer_data
{
    rhi_memory_usage MemoryUsage;
    rhi_buffer_usage Usage;
    rhi_buffer_state State;

    uint64_t Size;
    id<MTLBuffer> Buffer;
    uint64_t         BlitEncoder;
    rhi_buffer_data* NextBuild;
};

typedef rhi_buffer_data* rhi_buffer;

struct rhi_heap_data
{
    id<MTLHeap> Heap;
    rhi_heap_kind Kind;
    uint32_t      Placed;
    uint64_t      Size;
};

typedef rhi_heap_data* rhi_heap;

struct rhi_texture_data
{
    rhi_texture_format Format;
    rhi_texture_usage  Usage;
    rhi_texture_state  State;

    id<MTLTexture> Texture;
    uint64_t MemorySize;
    uint64_t BlitEncoder;
    rhi_heap Heap;
    uint64_t HeapOffset;
    uint64_t HeapSize;
};

typedef rhi_texture_data* rhi_texture;

struct rhi_texture_view_data
{
    id<MTLTexture> View;

    rhi_texture Texture;
    bool        DescriptorDirty;
};

typedef rhi_texture_view_data* rhi_texture_view;
typedef rhi_texture_view rhi_depth_stencil_view;
typedef rhi_texture_view rhi_sampled_texture_view;
typedef rhi_texture_view rhi_render_target_view;

struct rhi_sampler_data
{
    id<MTLSamplerState> Sampler;

    bool DescriptorDirty;
};

typedef rhi_sampler_data* rhi_sampler;

struct rhi_shader_data
{
    id<MTLFunction> Function;
};

typedef rhi_shader_data* rhi_shader;

struct rhi_compute_pipeline_data
{
    id<MTLComputePipelineState> Pipeline;

    uint32_t ThreadsX;
    uint32_t ThreadsY;
    uint32_t ThreadsZ;
    uint32_t BufferMask;
    bool     RayQuery;
};

typedef rhi_compute_pipeline_data* rhi_compute_pipeline;

struct rhi_acceleration_structure_data
{
    uint32_t GeometryCount;
    uint32_t ChildCount;
    uint32_t InstanceCapacity;
    bool     Built;

    id<MTLAccelerationStructure> Structure;

    rhi_buffer                       Scratch;
    rhi_acceleration_structure_data* Children[RHI_MAX_ACCELERATION_STRUCTURES];
};

typedef rhi_acceleration_structure_data* rhi_acceleration_structure;

struct rhi_graphics_pipeline_data
{
    id<MTLRenderPipelineState> Pipeline;
    id<MTLDepthStencilState> DepthState;

    MTLCullMode CullMode;
    MTLWinding  Winding;
};

typedef rhi_graphics_pipeline_data* rhi_graphics_pipeline;

struct rhi_cmdlist_data
{
    uint32_t Flags;
    uint32_t PassCount;
    uint32_t DrawCount;

    id<MTLCommandBuffer> CommandBuffer;
    id<MTLRenderCommandEncoder> Render;

    MTLRenderPassDescriptor* Pass;
#if RHI_NAMES
    NSString* PassName;
#endif
    id<MTLBlitCommandEncoder> Blit;
    id<MTLFence> Fence;

    uint64_t                   BlitEncoder;
    rhi_graphics_pipeline      BoundGraphicsPipeline;
    rhi_compute_pipeline       BoundComputePipeline;
    rhi_buffer                 ComputeBuffers[RHI_MAX_COMPUTE_BUFFERS];
    uint64_t                   ComputeOffsets[RHI_MAX_COMPUTE_BUFFERS];
    rhi_acceleration_structure ComputeAccelerationStructure;
    rhi_buffer                 BuildBuffers;
    rhi_buffer                 VertexBuffers[23];
    uint64_t                   VertexOffsets[23];
    rhi_buffer                 Constants;
    rhi_buffer                 IndexBuffer;
    uint64_t                   IndexOffset;
    uint64_t                   PassConstantHead;
    uint64_t                   DrawConstantHead;
};

typedef rhi_cmdlist_data* rhi_cmdlist;

struct metal_device_queue
{
    id<MTLCommandQueue> Queue;

    rhi_cmdlist Cmd;
};

#define METAL_PRESENTS 8
#define METAL_DISPLAY_LAG 2
#define METAL_PRESENT_TIMEOUT_NS 100000000ull

struct metal_present
{
    uint64_t Count;
    uint64_t At;
};

struct rhi_state
{
    uint32_t         Flags;
    rhi_capabilities Capabilities;
    float            ClearColor[4];
    uint64_t         FrameMarkerIndex;
    id<MTLDevice> Dev;

    NSAutoreleasePool*               Pool;
    rhi_limits                       Limits;
    uint64_t                         EncoderSerial;
    metal_device_queue               GraphicsQueue;
    rhi_cmdlist_data*                CmdLists;
    rhi_buffer_data*                 Buffers;
    rhi_texture_data*                Textures;
    rhi_heap_data*                   Heaps;
    rhi_texture_view_data*           DepthStencilViews;
    rhi_texture_view_data*           RenderTargetViews;
    rhi_texture_view_data*           SampledTextureViews;
    rhi_sampler_data*                Samplers;
    rhi_shader_data*                 Shaders;
    rhi_graphics_pipeline_data*      GraphicsPipelines;
    rhi_compute_pipeline_data*       ComputePipelines;
    rhi_acceleration_structure_data* AccelerationStructures;
    id<MTLArgumentEncoder> TextureEncoder;
    id<MTLArgumentEncoder> SamplerEncoder;
    id<MTLBuffer> TextureTable;
    id<MTLBuffer> SamplerTable;
    id<MTLRenderPipelineState> ScalePipeline;
    MTLPixelFormat ScalePipelineFormat;

    rhi_timing  Timing;
    rhi_latency Latency;

#if !defined(NYLA_HEADLESS)
    CAMetalLayer* Layer;
    id<CAMetalDrawable> Drawable;
    dispatch_semaphore_t PresentSignal;
    metal_present        Presents[METAL_PRESENTS];
    uint64_t             PresentFrames[METAL_PRESENTS];
    uint64_t             PresentCount;
    uint64_t             PresentSeen;

    rhi_texture_data      Backbuffer;
    rhi_texture_view_data BackbufferView;
#endif
};
