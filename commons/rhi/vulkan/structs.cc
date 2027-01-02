#define RHI_PRESENT_STATE TextureState_External

#define VK_GLOBAL_PROCS(X)                    \
    X(vkCreateInstance)                       \
    X(vkEnumerateInstanceExtensionProperties) \
    X(vkEnumerateInstanceLayerProperties)

#define VK_INSTANCE_PROCS(X)                      \
    X(vkDestroyInstance)                          \
    X(vkDestroyDebugUtilsMessengerEXT)            \
    X(vkGetPhysicalDeviceFormatProperties)        \
    X(vkGetDeviceProcAddr)                        \
    X(vkCreateDevice)                             \
    X(vkEnumeratePhysicalDevices)                 \
    X(vkEnumerateDeviceExtensionProperties)       \
    X(vkGetPhysicalDeviceProperties)              \
    X(vkGetPhysicalDeviceProperties2)             \
    X(vkGetPhysicalDeviceFeatures)                \
    X(vkGetPhysicalDeviceFeatures2)               \
    X(vkGetPhysicalDeviceFormatProperties2)       \
    X(vkGetPhysicalDeviceImageFormatProperties2)  \
    X(vkGetPhysicalDeviceExternalFenceProperties) \
    X(vkGetPhysicalDeviceMemoryProperties)        \
    X(vkGetPhysicalDeviceQueueFamilyProperties)   \
    X(vkCreateDebugUtilsMessengerEXT)

#define VK_DEVICE_PROCS(X)                        \
    X(vkDestroyDevice)                            \
    X(vkDestroySemaphore)                         \
    X(vkDestroyCommandPool)                       \
    X(vkDestroyDescriptorPool)                    \
    X(vkDestroyDescriptorSetLayout)               \
    X(vkGetDeviceQueue)                           \
    X(vkCreateCommandPool)                        \
    X(vkAllocateCommandBuffers)                   \
    X(vkFreeCommandBuffers)                       \
    X(vkResetCommandBuffer)                       \
    X(vkBeginCommandBuffer)                       \
    X(vkEndCommandBuffer)                         \
    X(vkCreateSemaphore)                          \
    X(vkWaitSemaphores)                           \
    X(vkQueueSubmit)                              \
    X(vkCreateDescriptorPool)                     \
    X(vkCreateDescriptorSetLayout)                \
    X(vkAllocateDescriptorSets)                   \
    X(vkUpdateDescriptorSets)                     \
    X(vkCreateBuffer)                             \
    X(vkDestroyBuffer)                            \
    X(vkGetBufferMemoryRequirements)              \
    X(vkCreateImage)                              \
    X(vkDestroyImage)                             \
    X(vkGetImageMemoryRequirements)               \
    X(vkGetDeviceImageMemoryRequirements)         \
    X(vkGetImageSubresourceLayout)                \
    X(vkGetMemoryFdKHR)                           \
    X(vkGetMemoryFdPropertiesKHR)                 \
    X(vkGetFenceFdKHR)                            \
    X(vkCreateFence)                              \
    X(vkDestroyFence)                             \
    X(vkGetImageDrmFormatModifierPropertiesEXT)   \
    X(vkAllocateMemory)                           \
    X(vkFreeMemory)                               \
    X(vkBindBufferMemory)                         \
    X(vkBindImageMemory)                          \
    X(vkMapMemory)                                \
    X(vkUnmapMemory)                              \
    X(vkInvalidateMappedMemoryRanges)             \
    X(vkCreateImageView)                          \
    X(vkDestroyImageView)                         \
    X(vkCreateSampler)                            \
    X(vkDestroySampler)                           \
    X(vkCreateShaderModule)                       \
    X(vkDestroyShaderModule)                      \
    X(vkCreatePipelineLayout)                     \
    X(vkDestroyPipelineLayout)                    \
    X(vkCreateGraphicsPipelines)                  \
    X(vkCreateComputePipelines)                   \
    X(vkResetDescriptorPool)                      \
    X(vkGetBufferDeviceAddress)                   \
    X(vkCmdDispatch)                              \
    X(vkCreateAccelerationStructureKHR)           \
    X(vkDestroyAccelerationStructureKHR)          \
    X(vkGetAccelerationStructureBuildSizesKHR)    \
    X(vkGetAccelerationStructureDeviceAddressKHR) \
    X(vkCmdBuildAccelerationStructuresKHR)        \
    X(vkDestroyPipeline)                          \
    X(vkCmdPipelineBarrier2)                      \
    X(vkCmdBindDescriptorSets)                    \
    X(vkCmdCopyBuffer)                            \
    X(vkCmdCopyBufferToImage)                     \
    X(vkCmdCopyImageToBuffer)                     \
    X(vkCmdCopyImage)                             \
    X(vkCmdBeginRendering)                        \
    X(vkCmdEndRendering)                          \
    X(vkCmdSetViewport)                           \
    X(vkCmdSetScissor)                            \
    X(vkCmdClearAttachments)                      \
    X(vkCmdBindPipeline)                          \
    X(vkCmdBindVertexBuffers)                     \
    X(vkCmdBindIndexBuffer)                       \
    X(vkCmdDraw)                                  \
    X(vkCmdDrawIndexed)                           \
    X(vkSetDebugUtilsObjectNameEXT)               \
    X(vkCmdBeginDebugUtilsLabelEXT)               \
    X(vkCmdEndDebugUtilsLabelEXT)                 \
    X(vkCreateQueryPool)                          \
    X(vkDestroyQueryPool)                         \
    X(vkCmdResetQueryPool)                        \
    X(vkCmdWriteTimestamp)                        \
    X(vkGetQueryPoolResults)

struct vulkan_procs
{
    void*                     Lib;
    PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr;

#define VK_DECL(name) PFN_##name name;
    VK_GLOBAL_PROCS(VK_DECL)
    VK_INSTANCE_PROCS(VK_DECL)
    VK_DEVICE_PROCS(VK_DECL)
#undef VK_DECL
};

enum vulkan_flags
{
    VulkanFlag_Used = 1 << 0,
    VulkanFlag_DescriptorWritten = 1 << 1,
    VulkanFlag_Dirty = 1 << 2,
    VulkanFlag_Dynamic = 1 << 3,
};

struct rhi_buffer_data
{
    uint32_t         Flags;
    rhi_buffer_state State;

    VkBuffer         Buffer;
    uint64_t         Size;
    rhi_memory_usage MemoryUsage;
    rhi_buffer_usage Usage;
    rhi_buffer_data* NextTextureCopy;
    VkDeviceMemory   Memory;
    uint8_t*         Mapped;

    uint32_t        DirtyBegin;
    uint32_t        DirtyEnd;
    VkDeviceAddress Address;
};

typedef rhi_buffer_data* rhi_buffer;

struct rhi_heap_data
{
    uint32_t       Flags;
    rhi_heap_kind  Kind;
    uint32_t       MemoryType;
    uint32_t       Placed;
    uint64_t       Size;
    VkDeviceMemory Memory;
};

typedef rhi_heap_data* rhi_heap;

struct rhi_texture_data
{
    uint32_t          Flags;
    uint32_t          MipLevels;
    rhi_texture_usage Usage;
    rhi_texture_state State;

    VkImage            Image;
    VkDeviceMemory     Memory;
    uint64_t           MemorySize;
    rhi_heap           Heap;
    uint64_t           HeapOffset;
    uint64_t           HeapSize;
    VkImageLayout      Layout;
    VkFormat           Format;
    VkImageAspectFlags AspectMask;
    VkExtent3D         Extent;
};

typedef rhi_texture_data* rhi_texture;

struct rhi_shared_texture
{
    int      Fd;
    uint64_t Modifier;
    uint32_t Offset;
    uint32_t Pitch;
};

struct rhi_texture_view_data
{
    uint32_t        Flags;
    VkImageViewType ImageViewType;

    rhi_texture Texture;

    VkImageView             ImageView;
    VkFormat                Format;
    VkImageSubresourceRange SubresourceRange;
};

typedef rhi_texture_view_data* rhi_texture_view;
typedef rhi_texture_view rhi_depth_stencil_view;
typedef rhi_texture_view rhi_sampled_texture_view;
typedef rhi_texture_view rhi_render_target_view;

struct rhi_sampler_data
{
    uint32_t Flags;

    VkSampler Sampler;
};

typedef rhi_sampler_data* rhi_sampler;

struct rhi_shader_data
{
    uint32_t Flags;

    uint32_t* Spv;
    uint64_t  SpvCount;
};

typedef rhi_shader_data* rhi_shader;

struct rhi_compute_pipeline_data
{
    VkPipeline            Pipeline;
    VkPipelineLayout      Layout;
    VkDescriptorSetLayout BuffersLayout;
    uint32_t              ThreadsX;
    uint32_t              ThreadsY;
    uint32_t              ThreadsZ;
    uint32_t              BufferMask;
    bool                  RayQuery;
};

typedef rhi_compute_pipeline_data* rhi_compute_pipeline;

struct rhi_acceleration_structure_data
{
    VkAccelerationStructureKHR Structure;
    VkDeviceAddress            Address;
    rhi_buffer                 Storage;
    rhi_buffer                 Scratch;
    uint64_t                   ScratchOffset;
    uint32_t                   GeometryCount;
    uint32_t                   InstanceCapacity;
    bool                       Built;
};

typedef rhi_acceleration_structure_data* rhi_acceleration_structure;

struct rhi_graphics_pipeline_data
{
    uint32_t            Flags;
    VkPipelineBindPoint BindPoint;

    VkPipelineLayout Layout;
    VkPipeline       Pipeline;
};

typedef rhi_graphics_pipeline_data* rhi_graphics_pipeline;

struct rhi_cmdlist_data
{
    uint32_t       Flags;
    rhi_queue_type QueueType;

    VkCommandBuffer            Cmdbuf;
    uint64_t                   CompletionValue;
    rhi_buffer                 TextureCopyBuffers;
    rhi_graphics_pipeline      BoundGraphicsPipeline;
    rhi_compute_pipeline       BoundComputePipeline;
    rhi_buffer                 ComputeBuffers[RHI_MAX_COMPUTE_BUFFERS];
    uint64_t                   ComputeOffsets[RHI_MAX_COMPUTE_BUFFERS];
    rhi_acceleration_structure ComputeAccelerationStructure;
    VkDescriptorPool           ComputeDescriptorPool;
    uint32_t                   DispatchCount;
    bool                       InPass;

    uint32_t FrameConstantHead;
    uint32_t PassConstantHead;
    uint32_t DrawConstantHead;
};

typedef rhi_cmdlist_data* rhi_cmdlist;

struct rhi_buffer_view_data
{
    uint32_t Flags;
    uint32_t Size;

    rhi_buffer Buffer;
    uint32_t   Offset;
    uint32_t   Range;
};

struct rhi_descriptor_table
{
    VkDescriptorSetLayout Layout;
    VkDescriptorSet       Set;
};

struct vulkan_device_queue
{
    VkQueue       Queue;
    uint32_t      QueueFamilyIndex;
    VkCommandPool CmdPool;
    rhi_cmdlist   Cmd;
    uint64_t      CmdDone;
    VkSemaphore   Timeline;
    uint64_t      TimelineNext;
};

struct rhi_state
{
    uint32_t               Flags;
    float                  ClearColor[4];
    bool                   PreserveOutput;
    uint64_t               FrameMarkerIndex;
    VkAllocationCallbacks* vkAlloc;

    rhi_limits       Limits;
    rhi_capabilities Capabilities;
    uint32_t         AccelerationStructureScratchAlignment;

    VkInstance                       Instance;
    VkDebugUtilsMessengerEXT         DebugMessenger;
    VkDevice                         Dev;
    VkPhysicalDevice                 PhysDev;
    VkPhysicalDeviceProperties       PhysDevProps;
    VkPhysicalDeviceMemoryProperties PhysDevMemProps;
    bool                             DrmDevice;
    uint32_t                         DrmMajor;
    uint32_t                         DrmMinor;
    VkDescriptorPool                 DescriptorPool;
    VkFence                          ExportFence;

    VkQueryPool GpuTimestamps;
    uint32_t    GpuTimestampBits;
    bool        GpuTimingPending;

#if !defined(NYLA_HEADLESS)
    uint64_t       VsyncRefreshNs;

    struct
    {
        rhi_render_target_view View;
        uint64_t               Presented;
    } SwapChain[16];

    uint32_t    SwapChainCount;
    uint32_t    SwapChainIndex;
    uint64_t    WaylandFrameDoneAt;
#endif

    rhi_cmdlist_data*                CmdLists;
    rhi_buffer_data*                 Buffers;
    rhi_buffer_view_data*            ConstantBufferViews;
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
    VkDescriptorSetLayout            ComputeConstantsLayout;
    VkDescriptorSetLayout            ComputeAccelerationStructureLayout;

    rhi_descriptor_table ConstantsDescriptorTable;
    rhi_buffer           ConstantsUniformBuffer;
    rhi_descriptor_table TexturesDescriptorTable;
    rhi_descriptor_table SamplersDescriptorTable;

    vulkan_device_queue GraphicsQueue;

    vulkan_procs Procs;
    rhi_timing   Timing;
    rhi_latency  Latency;
};

struct vulkan_texture_state_sync_info
{
    VkPipelineStageFlags2 Stage;
    VkAccessFlags2        Access;
    VkImageLayout         Layout;
};
