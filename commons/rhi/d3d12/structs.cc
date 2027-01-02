#define RHI_PRESENT_STATE TextureState_Present

enum d3d12_flags
{
    D3D12Flag_Used = 1u << 0,
    D3D12Flag_Dirty = 1u << 1,
    D3D12Flag_DescriptorWritten = 1u << 2,
};

struct rhi_buffer_data
{
    uint32_t              Flags;
    rhi_buffer_usage      Usage;
    rhi_memory_usage      MemoryUsage;
    rhi_buffer_state      State;
    D3D12_RESOURCE_STATES ResourceState;

    uint64_t                  Size;
    ID3D12Resource*           Resource;
    D3D12_GPU_VIRTUAL_ADDRESS GpuAddress;
    uint8_t*                  Mapped;

    uint64_t         DirtyBegin;
    uint64_t         DirtyEnd;
    rhi_buffer_data* NextBuild;
};

typedef rhi_buffer_data* rhi_buffer;

struct rhi_heap_data
{
    uint32_t      Flags;
    rhi_heap_kind Kind;
    uint32_t      Placed;
    uint64_t      Size;
    ID3D12Heap*   Heap;
};

typedef rhi_heap_data* rhi_heap;

struct rhi_texture_data
{
    uint32_t              Flags;
    uint32_t              Width;
    uint32_t              Height;
    uint32_t              MipLevels;
    rhi_texture_format    Format;
    rhi_texture_usage     Usage;
    rhi_texture_state     State;
    D3D12_RESOURCE_STATES ResourceState;
    DXGI_FORMAT           DxgiFormat;
    DXGI_FORMAT           DxgiResourceFormat;

    ID3D12Resource* Resource;
    uint64_t        MemorySize;
    bool            OwnsResource;
    bool            NeedsDiscard;
    rhi_heap_data*  Heap;
    uint64_t        HeapOffset;
    uint64_t        HeapSize;
};

typedef rhi_texture_data* rhi_texture;

struct rhi_texture_view_data
{
    uint32_t           Flags;
    rhi_texture_format Format;
    DXGI_FORMAT        DxgiFormat;
    uint32_t           Index;

    rhi_texture                 Texture;
    D3D12_CPU_DESCRIPTOR_HANDLE Cpu;
    D3D12_GPU_DESCRIPTOR_HANDLE Gpu;
};

typedef rhi_texture_view_data* rhi_texture_view;
typedef rhi_texture_view rhi_depth_stencil_view;
typedef rhi_texture_view rhi_sampled_texture_view;
typedef rhi_texture_view rhi_render_target_view;

struct rhi_sampler_data
{
    uint32_t Flags;
    uint32_t Index;

    D3D12_CPU_DESCRIPTOR_HANDLE Cpu;
    D3D12_GPU_DESCRIPTOR_HANDLE Gpu;
};

typedef rhi_sampler_data* rhi_sampler;

struct rhi_shader_data
{
    uint32_t              Flags;
    rhi_shader_stage      Stage;
    D3D12_SHADER_BYTECODE Bytecode;
};

typedef rhi_shader_data* rhi_shader;

struct rhi_compute_pipeline_data
{
    ID3D12PipelineState* Pso;
    uint32_t             ThreadsX;
    uint32_t             ThreadsY;
    uint32_t             ThreadsZ;
    uint32_t             BufferMask;
    bool                 RayQuery;
};

typedef rhi_compute_pipeline_data* rhi_compute_pipeline;

struct rhi_acceleration_structure_data
{
    rhi_buffer Storage;
    rhi_buffer Scratch;
    uint32_t   GeometryCount;
    uint32_t   InstanceCapacity;
    bool       Built;
};

typedef rhi_acceleration_structure_data* rhi_acceleration_structure;

#define D3D12_VERTEX_BINDINGS 8

struct rhi_graphics_pipeline_data
{
    uint32_t Flags;
    uint32_t VertexStrides[D3D12_VERTEX_BINDINGS];

    ID3D12PipelineState* Pso;
};

typedef rhi_graphics_pipeline_data* rhi_graphics_pipeline;

struct rhi_cmdlist_data
{
    uint32_t       Flags;
    rhi_queue_type QueueType;
    uint32_t       VertexBindingMask;
    uint32_t       FrameConstantHead;
    uint32_t       PassConstantHead;
    uint32_t       DrawConstantHead;

    uint64_t                   CompletionValue;
    rhi_graphics_pipeline      BoundGraphicsPipeline;
    rhi_compute_pipeline       BoundComputePipeline;
    rhi_buffer                 ComputeBuffers[RHI_MAX_COMPUTE_BUFFERS];
    uint64_t                   ComputeOffsets[RHI_MAX_COMPUTE_BUFFERS];
    rhi_acceleration_structure ComputeAccelerationStructure;
    rhi_buffer                 BuildBuffers;
    D3D12_VERTEX_BUFFER_VIEW   VertexViews[D3D12_VERTEX_BINDINGS];

    ID3D12CommandAllocator*     Allocator;
    ID3D12GraphicsCommandList*  List;
    ID3D12GraphicsCommandList4* RaytracingList;
    D3D12_CPU_DESCRIPTOR_HANDLE PassTarget;

    bool InPass;
};

typedef rhi_cmdlist_data* rhi_cmdlist;

struct d3d12_device_queue
{
    rhi_queue_type      Type;
    ID3D12CommandQueue* Queue;
    ID3D12Fence*        Fence;
    uint64_t            FenceValue;
    HANDLE              FenceEvent;

    rhi_cmdlist Cmd;
};

typedef HRESULT(WINAPI* dwm_get_composition_timing_info)(HWND, DWM_TIMING_INFO*);

struct rhi_state
{
    uint32_t         Flags;
    uint64_t         FrameMarkerIndex;
    ID3D12QueryHeap* GpuTimestamps;
    ID3D12Resource*  GpuTimestampReadback;
    uint64_t         GpuTimestampFrequency;
    bool             GpuTimingPending;
    rhi_limits       Limits;
    rhi_capabilities Capabilities;

    IDXGIFactory4* Factory;
    ID3D12Device*  Dev;
    ID3D12Device5* RaytracingDevice;

#if !defined(NYLA_HEADLESS)
    IDXGISwapChain3*                Swapchain;
    HANDLE                          FrameLatencyWaitable;
    bool                            FrameLatencyWaitPending;
    uint64_t                        FrameLatencyFrame;
    dwm_get_composition_timing_info DwmGetCompositionTimingInfo;
    uint32_t                        SwapChainCount;
    uint32_t                        SwapChainIndex;
    uint64_t                        SwapChainPresented[16];
    RECT                            PresentRects[RHI_MAX_PRESENT_RECTS];
    uint32_t                        PresentRectCount;
    rhi_texture_data                SwapChainTextures[16];
    rhi_texture_view_data           SwapChainViews[16];
#endif

    ID3D12DescriptorHeap* RtvHeap;
    ID3D12DescriptorHeap* DsvHeap;
    ID3D12DescriptorHeap* SrvHeap;
    ID3D12DescriptorHeap* SamplerHeap;

    uint32_t RtvDescriptorSize;
    uint32_t DsvDescriptorSize;
    uint32_t SrvDescriptorSize;
    uint32_t SamplerDescriptorSize;

    ID3D12RootSignature* RootSignature;
    ID3D12RootSignature* ComputeRootSignature;

    rhi_buffer ConstantsBuffer;

    d3d12_device_queue GraphicsQueue;

    rhi_cmdlist_data*                CmdLists;
    rhi_buffer_data*                 Buffers;
    rhi_texture_data*                Textures;
    rhi_heap_data*                   Heaps;
    rhi_texture_view_data*           SampledTextureViews;
    rhi_texture_view_data*           RenderTargetViews;
    rhi_texture_view_data*           DepthStencilViews;
    rhi_sampler_data*                Samplers;
    rhi_shader_data*                 Shaders;
    rhi_graphics_pipeline_data*      GraphicsPipelines;
    rhi_compute_pipeline_data*       ComputePipelines;
    rhi_acceleration_structure_data* AccelerationStructures;

    float ClearColor[4];
    bool  PreserveOutput;

    rhi_timing  Timing;
    rhi_latency Latency;
};
