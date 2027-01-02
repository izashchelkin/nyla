static void*
VulkanLoadProc(const char* Name)
{
    return dlsym(RhiState->Procs.Lib, Name);
}

static bool
VulkanLoadGlobalProcs()
{
    if (!RhiState->Procs.Lib) {
        RhiState->Procs.Lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    }

    if (!RhiState->Procs.Lib)
        return false;

    RhiState->Procs.vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)VulkanLoadProc("vkGetInstanceProcAddr");
    if (!RhiState->Procs.vkGetInstanceProcAddr)
        return false;

#define VK_LOAD_GLOBAL(name) RhiState->Procs.name = (PFN_##name)RhiState->Procs.vkGetInstanceProcAddr(nullptr, #name);

    VK_GLOBAL_PROCS(VK_LOAD_GLOBAL)

#undef VK_LOAD_GLOBAL

    return RhiState->Procs.vkCreateInstance && RhiState->Procs.vkEnumerateInstanceExtensionProperties &&
           RhiState->Procs.vkEnumerateInstanceLayerProperties;
}

static bool
VulkanLoadInstanceProcs(VkInstance Instance)
{
    ASSERT_ALWAYS(RhiState->Procs.vkGetInstanceProcAddr);

#define VK_LOAD_INSTANCE(name) RhiState->Procs.name = (PFN_##name)RhiState->Procs.vkGetInstanceProcAddr(Instance, #name);

    VK_INSTANCE_PROCS(VK_LOAD_INSTANCE)

#undef VK_LOAD_INSTANCE

    return RhiState->Procs.vkGetDeviceProcAddr != nullptr;
}

static bool
VulkanLoadDeviceProcs(VkDevice Device)
{
    ASSERT_ALWAYS(RhiState->Procs.vkGetDeviceProcAddr);

#define VK_LOAD_DEVICE(name) RhiState->Procs.name = (PFN_##name)RhiState->Procs.vkGetDeviceProcAddr(Device, #name);

    VK_DEVICE_PROCS(VK_LOAD_DEVICE)

#undef VK_LOAD_DEVICE

    return true;
}

#define UNPAREN(...) __VA_ARGS__

#define VK_WRAP_RESULT(ret, name, params, callargs)   \
    static ret name UNPAREN(params)                   \
    {                                                 \
        ASSERT_ALWAYS(RhiState->Procs.name);           \
        return RhiState->Procs.name UNPAREN(callargs); \
    }

#define VK_WRAP_VOID(name, params, callargs)   \
    static void name UNPAREN(params)           \
    {                                          \
        ASSERT_ALWAYS(RhiState->Procs.name);    \
        RhiState->Procs.name UNPAREN(callargs); \
    }

VK_WRAP_RESULT(VkResult, vkCreateInstance,
               (const VkInstanceCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator,
                VkInstance* pInstance),
               (pCreateInfo, pAllocator, pInstance))

VK_WRAP_RESULT(VkResult, vkEnumerateInstanceExtensionProperties,
               (const char* pLayerName, uint32_t* pPropertyCount, VkExtensionProperties* pProperties),
               (pLayerName, pPropertyCount, pProperties))

VK_WRAP_RESULT(VkResult, vkEnumerateInstanceLayerProperties, (uint32_t* pPropertyCount, VkLayerProperties* pProperties),
               (pPropertyCount, pProperties))

VK_WRAP_RESULT(VkResult, vkCreateDevice,
               (VkPhysicalDevice physicalDevice, const VkDeviceCreateInfo* pCreateInfo,
                const VkAllocationCallbacks* pAllocator, VkDevice* pDevice),
               (physicalDevice, pCreateInfo, pAllocator, pDevice))

VK_WRAP_RESULT(VkResult, vkEnumeratePhysicalDevices,
               (VkInstance instance, uint32_t* pPhysicalDeviceCount, VkPhysicalDevice* pPhysicalDevices),
               (instance, pPhysicalDeviceCount, pPhysicalDevices))

VK_WRAP_RESULT(VkResult, vkEnumerateDeviceExtensionProperties,
               (VkPhysicalDevice physicalDevice, const char* pLayerName, uint32_t* pPropertyCount,
                VkExtensionProperties* pProperties),
               (physicalDevice, pLayerName, pPropertyCount, pProperties))

VK_WRAP_VOID(vkGetPhysicalDeviceProperties, (VkPhysicalDevice physicalDevice, VkPhysicalDeviceProperties* pProperties),
             (physicalDevice, pProperties))

VK_WRAP_VOID(vkGetPhysicalDeviceFeatures, (VkPhysicalDevice physicalDevice, VkPhysicalDeviceFeatures* pFeatures),
             (physicalDevice, pFeatures))

VK_WRAP_VOID(vkGetPhysicalDeviceMemoryProperties,
             (VkPhysicalDevice physicalDevice, VkPhysicalDeviceMemoryProperties* pMemoryProperties),
             (physicalDevice, pMemoryProperties))

VK_WRAP_VOID(vkGetPhysicalDeviceQueueFamilyProperties,
             (VkPhysicalDevice physicalDevice, uint32_t* pQueueFamilyPropertyCount,
              VkQueueFamilyProperties* pQueueFamilyProperties),
             (physicalDevice, pQueueFamilyPropertyCount, pQueueFamilyProperties))

VK_WRAP_RESULT(VkResult, vkCreateDebugUtilsMessengerEXT,
               (VkInstance instance, const VkDebugUtilsMessengerCreateInfoEXT* pCreateInfo,
                const VkAllocationCallbacks* pAllocator, VkDebugUtilsMessengerEXT* pMessenger),
               (instance, pCreateInfo, pAllocator, pMessenger))

VK_WRAP_VOID(vkGetDeviceQueue, (VkDevice device, uint32_t queueFamilyIndex, uint32_t queueIndex, VkQueue* pQueue),
             (device, queueFamilyIndex, queueIndex, pQueue))

VK_WRAP_RESULT(VkResult, vkCreateCommandPool,
               (VkDevice device, const VkCommandPoolCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator,
                VkCommandPool* pCommandPool),
               (device, pCreateInfo, pAllocator, pCommandPool))

VK_WRAP_RESULT(VkResult, vkAllocateCommandBuffers,
               (VkDevice device, const VkCommandBufferAllocateInfo* pAllocateInfo, VkCommandBuffer* pCommandBuffers),
               (device, pAllocateInfo, pCommandBuffers))

VK_WRAP_VOID(vkFreeCommandBuffers,
             (VkDevice device, VkCommandPool commandPool, uint32_t commandBufferCount,
              const VkCommandBuffer* pCommandBuffers),
             (device, commandPool, commandBufferCount, pCommandBuffers))

VK_WRAP_RESULT(VkResult, vkResetCommandBuffer, (VkCommandBuffer commandBuffer, VkCommandBufferResetFlags flags),
               (commandBuffer, flags))

VK_WRAP_RESULT(VkResult, vkBeginCommandBuffer,
               (VkCommandBuffer commandBuffer, const VkCommandBufferBeginInfo* pBeginInfo), (commandBuffer, pBeginInfo))

VK_WRAP_RESULT(VkResult, vkEndCommandBuffer, (VkCommandBuffer commandBuffer), (commandBuffer))

VK_WRAP_RESULT(VkResult, vkCreateSemaphore,
               (VkDevice device, const VkSemaphoreCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator,
                VkSemaphore* pSemaphore),
               (device, pCreateInfo, pAllocator, pSemaphore))

VK_WRAP_RESULT(VkResult, vkWaitSemaphores, (VkDevice device, const VkSemaphoreWaitInfo* pWaitInfo, uint64_t timeout),
               (device, pWaitInfo, timeout))

VK_WRAP_RESULT(VkResult, vkQueueSubmit,
               (VkQueue queue, uint32_t submitCount, const VkSubmitInfo* pSubmits, VkFence fence),
               (queue, submitCount, pSubmits, fence))

VK_WRAP_RESULT(VkResult, vkCreateDescriptorPool,
               (VkDevice device, const VkDescriptorPoolCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator,
                VkDescriptorPool* pDescriptorPool),
               (device, pCreateInfo, pAllocator, pDescriptorPool))

VK_WRAP_RESULT(VkResult, vkCreateDescriptorSetLayout,
               (VkDevice device, const VkDescriptorSetLayoutCreateInfo* pCreateInfo,
                const VkAllocationCallbacks* pAllocator, VkDescriptorSetLayout* pSetLayout),
               (device, pCreateInfo, pAllocator, pSetLayout))

VK_WRAP_RESULT(VkResult, vkAllocateDescriptorSets,
               (VkDevice device, const VkDescriptorSetAllocateInfo* pAllocateInfo, VkDescriptorSet* pDescriptorSets),
               (device, pAllocateInfo, pDescriptorSets))

VK_WRAP_VOID(vkUpdateDescriptorSets,
             (VkDevice device, uint32_t descriptorWriteCount, const VkWriteDescriptorSet* pDescriptorWrites,
              uint32_t descriptorCopyCount, const VkCopyDescriptorSet* pDescriptorCopies),
             (device, descriptorWriteCount, pDescriptorWrites, descriptorCopyCount, pDescriptorCopies))

VK_WRAP_RESULT(VkResult, vkCreateBuffer,
               (VkDevice device, const VkBufferCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator,
                VkBuffer* pBuffer),
               (device, pCreateInfo, pAllocator, pBuffer))

VK_WRAP_VOID(vkDestroyBuffer, (VkDevice device, VkBuffer buffer, const VkAllocationCallbacks* pAllocator),
             (device, buffer, pAllocator))

VK_WRAP_VOID(vkGetBufferMemoryRequirements,
             (VkDevice device, VkBuffer buffer, VkMemoryRequirements* pMemoryRequirements),
             (device, buffer, pMemoryRequirements))

VK_WRAP_RESULT(VkResult, vkCreateImage,
               (VkDevice device, const VkImageCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator,
                VkImage* pImage),
               (device, pCreateInfo, pAllocator, pImage))

VK_WRAP_VOID(vkDestroyImage, (VkDevice device, VkImage image, const VkAllocationCallbacks* pAllocator),
             (device, image, pAllocator))

VK_WRAP_VOID(vkGetImageMemoryRequirements, (VkDevice device, VkImage image, VkMemoryRequirements* pMemoryRequirements),
             (device, image, pMemoryRequirements))

VK_WRAP_VOID(vkGetDeviceImageMemoryRequirements,
             (VkDevice device, const VkDeviceImageMemoryRequirements* pInfo,
              VkMemoryRequirements2* pMemoryRequirements),
             (device, pInfo, pMemoryRequirements))

VK_WRAP_RESULT(VkResult, vkAllocateMemory,
               (VkDevice device, const VkMemoryAllocateInfo* pAllocateInfo, const VkAllocationCallbacks* pAllocator,
                VkDeviceMemory* pMemory),
               (device, pAllocateInfo, pAllocator, pMemory))

VK_WRAP_VOID(vkFreeMemory, (VkDevice device, VkDeviceMemory memory, const VkAllocationCallbacks* pAllocator),
             (device, memory, pAllocator))

VK_WRAP_RESULT(VkResult, vkBindBufferMemory,
               (VkDevice device, VkBuffer buffer, VkDeviceMemory memory, VkDeviceSize memoryOffset),
               (device, buffer, memory, memoryOffset))

VK_WRAP_RESULT(VkResult, vkBindImageMemory,
               (VkDevice device, VkImage image, VkDeviceMemory memory, VkDeviceSize memoryOffset),
               (device, image, memory, memoryOffset))

VK_WRAP_RESULT(VkResult, vkMapMemory,
               (VkDevice device, VkDeviceMemory memory, VkDeviceSize offset, VkDeviceSize size, VkMemoryMapFlags flags,
                void** ppData),
               (device, memory, offset, size, flags, ppData))

VK_WRAP_VOID(vkUnmapMemory, (VkDevice device, VkDeviceMemory memory), (device, memory))

VK_WRAP_RESULT(VkResult, vkInvalidateMappedMemoryRanges,
               (VkDevice device, uint32_t memoryRangeCount, const VkMappedMemoryRange* pMemoryRanges),
               (device, memoryRangeCount, pMemoryRanges))

VK_WRAP_RESULT(VkResult, vkCreateImageView,
               (VkDevice device, const VkImageViewCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator,
                VkImageView* pView),
               (device, pCreateInfo, pAllocator, pView))

VK_WRAP_VOID(vkDestroyImageView, (VkDevice device, VkImageView imageView, const VkAllocationCallbacks* pAllocator),
             (device, imageView, pAllocator))

VK_WRAP_RESULT(VkResult, vkCreateSampler,
               (VkDevice device, const VkSamplerCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator,
                VkSampler* pSampler),
               (device, pCreateInfo, pAllocator, pSampler))

VK_WRAP_VOID(vkDestroySampler, (VkDevice device, VkSampler sampler, const VkAllocationCallbacks* pAllocator),
             (device, sampler, pAllocator))

VK_WRAP_RESULT(VkResult, vkCreateShaderModule,
               (VkDevice device, const VkShaderModuleCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator,
                VkShaderModule* pShaderModule),
               (device, pCreateInfo, pAllocator, pShaderModule))

VK_WRAP_VOID(vkDestroyShaderModule,
             (VkDevice device, VkShaderModule shaderModule, const VkAllocationCallbacks* pAllocator),
             (device, shaderModule, pAllocator))

VK_WRAP_RESULT(VkResult, vkCreatePipelineLayout,
               (VkDevice device, const VkPipelineLayoutCreateInfo* pCreateInfo, const VkAllocationCallbacks* pAllocator,
                VkPipelineLayout* pPipelineLayout),
               (device, pCreateInfo, pAllocator, pPipelineLayout))

VK_WRAP_VOID(vkDestroyPipelineLayout,
             (VkDevice device, VkPipelineLayout pipelineLayout, const VkAllocationCallbacks* pAllocator),
             (device, pipelineLayout, pAllocator))

VK_WRAP_RESULT(VkResult, vkCreateGraphicsPipelines,
               (VkDevice device, VkPipelineCache pipelineCache, uint32_t createInfoCount,
                const VkGraphicsPipelineCreateInfo* pCreateInfos, const VkAllocationCallbacks* pAllocator,
                VkPipeline* pPipelines),
               (device, pipelineCache, createInfoCount, pCreateInfos, pAllocator, pPipelines))

VK_WRAP_VOID(vkDestroyPipeline, (VkDevice device, VkPipeline pipeline, const VkAllocationCallbacks* pAllocator),
             (device, pipeline, pAllocator))

VK_WRAP_VOID(vkCmdPipelineBarrier2, (VkCommandBuffer commandBuffer, const VkDependencyInfo* pDependencyInfo),
             (commandBuffer, pDependencyInfo))

VK_WRAP_VOID(vkCmdBindDescriptorSets,
             (VkCommandBuffer commandBuffer, VkPipelineBindPoint pipelineBindPoint, VkPipelineLayout layout,
              uint32_t firstSet, uint32_t descriptorSetCount, const VkDescriptorSet* pDescriptorSets,
              uint32_t dynamicOffsetCount, const uint32_t* pDynamicOffsets),
             (commandBuffer, pipelineBindPoint, layout, firstSet, descriptorSetCount, pDescriptorSets,
              dynamicOffsetCount, pDynamicOffsets))

VK_WRAP_VOID(vkCmdCopyBuffer,
             (VkCommandBuffer commandBuffer, VkBuffer srcBuffer, VkBuffer dstBuffer, uint32_t regionCount,
              const VkBufferCopy* pRegions),
             (commandBuffer, srcBuffer, dstBuffer, regionCount, pRegions))

VK_WRAP_VOID(vkCmdCopyBufferToImage,
             (VkCommandBuffer commandBuffer, VkBuffer srcBuffer, VkImage dstImage, VkImageLayout dstImageLayout,
              uint32_t regionCount, const VkBufferImageCopy* pRegions),
             (commandBuffer, srcBuffer, dstImage, dstImageLayout, regionCount, pRegions))

VK_WRAP_VOID(vkCmdCopyImage,
             (VkCommandBuffer commandBuffer, VkImage srcImage, VkImageLayout srcImageLayout, VkImage dstImage,
              VkImageLayout dstImageLayout, uint32_t regionCount, const VkImageCopy* pRegions),
             (commandBuffer, srcImage, srcImageLayout, dstImage, dstImageLayout, regionCount, pRegions))

VK_WRAP_VOID(vkCmdCopyImageToBuffer,
             (VkCommandBuffer commandBuffer, VkImage srcImage, VkImageLayout srcImageLayout, VkBuffer dstBuffer,
              uint32_t regionCount, const VkBufferImageCopy* pRegions),
             (commandBuffer, srcImage, srcImageLayout, dstBuffer, regionCount, pRegions))

VK_WRAP_VOID(vkCmdBeginRendering, (VkCommandBuffer commandBuffer, const VkRenderingInfo* pRenderingInfo),
             (commandBuffer, pRenderingInfo))

VK_WRAP_VOID(vkCmdEndRendering, (VkCommandBuffer commandBuffer), (commandBuffer))

VK_WRAP_VOID(vkCmdSetViewport,
             (VkCommandBuffer commandBuffer, uint32_t firstViewport, uint32_t viewportCount,
              const VkViewport* pViewports),
             (commandBuffer, firstViewport, viewportCount, pViewports))

VK_WRAP_VOID(vkCmdSetScissor,
             (VkCommandBuffer commandBuffer, uint32_t firstScissor, uint32_t scissorCount, const VkRect2D* pScissors),
             (commandBuffer, firstScissor, scissorCount, pScissors))

VK_WRAP_VOID(vkCmdClearAttachments,
             (VkCommandBuffer commandBuffer, uint32_t attachmentCount, const VkClearAttachment* pAttachments,
              uint32_t rectCount, const VkClearRect* pRects),
             (commandBuffer, attachmentCount, pAttachments, rectCount, pRects))

VK_WRAP_VOID(vkCmdBindPipeline,
             (VkCommandBuffer commandBuffer, VkPipelineBindPoint pipelineBindPoint, VkPipeline pipeline),
             (commandBuffer, pipelineBindPoint, pipeline))

VK_WRAP_VOID(vkCmdBindVertexBuffers,
             (VkCommandBuffer commandBuffer, uint32_t firstBinding, uint32_t bindingCount, const VkBuffer* pBuffers,
              const VkDeviceSize* pOffsets),
             (commandBuffer, firstBinding, bindingCount, pBuffers, pOffsets))

VK_WRAP_VOID(vkCmdBindIndexBuffer,
             (VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset, VkIndexType indexType),
             (commandBuffer, buffer, offset, indexType))

VK_WRAP_VOID(vkCmdDraw,
             (VkCommandBuffer commandBuffer, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex,
              uint32_t firstInstance),
             (commandBuffer, vertexCount, instanceCount, firstVertex, firstInstance))

VK_WRAP_VOID(vkCmdDrawIndexed,
             (VkCommandBuffer commandBuffer, uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex,
              int32_t vertexOffset, uint32_t firstInstance),
             (commandBuffer, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance))

VK_WRAP_RESULT(VkResult, vkSetDebugUtilsObjectNameEXT,
               (VkDevice device, const VkDebugUtilsObjectNameInfoEXT* pNameInfo), (device, pNameInfo))

VK_WRAP_VOID(vkCmdBeginDebugUtilsLabelEXT, (VkCommandBuffer commandBuffer, const VkDebugUtilsLabelEXT* pLabelInfo),
             (commandBuffer, pLabelInfo))

VK_WRAP_VOID(vkCmdEndDebugUtilsLabelEXT, (VkCommandBuffer commandBuffer), (commandBuffer))

#undef VK_WRAP_VOID
#undef VK_WRAP_RESULT
#undef UNPAREN

#undef VK_DEVICE_PROCS
#undef VK_INSTANCE_PROCS
#undef VK_GLOBAL_PROCS

static const char*
string_VkResult(VkResult Res)
{
    switch (Res) {
    case VK_SUCCESS: {
        return "VK_SUCCESS";
    } break;

    case VK_NOT_READY: {
        return "VK_NOT_READY";
    } break;

    case VK_TIMEOUT: {
        return "VK_TIMEOUT";
    } break;

    case VK_EVENT_SET: {
        return "VK_EVENT_SET";
    } break;

    case VK_EVENT_RESET: {
        return "VK_EVENT_RESET";
    } break;

    case VK_INCOMPLETE: {
        return "VK_INCOMPLETE";
    } break;

    case VK_ERROR_OUT_OF_HOST_MEMORY: {
        return "VK_ERROR_OUT_OF_HOST_MEMORY";
    } break;

    case VK_ERROR_OUT_OF_DEVICE_MEMORY: {
        return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
    } break;

    case VK_ERROR_INITIALIZATION_FAILED: {
        return "VK_ERROR_INITIALIZATION_FAILED";
    } break;

    case VK_ERROR_DEVICE_LOST: {
        return "VK_ERROR_DEVICE_LOST";
    } break;

    case VK_ERROR_MEMORY_MAP_FAILED: {
        return "VK_ERROR_MEMORY_MAP_FAILED";
    } break;

    case VK_ERROR_LAYER_NOT_PRESENT: {
        return "VK_ERROR_LAYER_NOT_PRESENT";
    } break;

    case VK_ERROR_EXTENSION_NOT_PRESENT: {
        return "VK_ERROR_EXTENSION_NOT_PRESENT";
    } break;

    case VK_ERROR_FEATURE_NOT_PRESENT: {
        return "VK_ERROR_FEATURE_NOT_PRESENT";
    } break;

    case VK_ERROR_INCOMPATIBLE_DRIVER: {
        return "VK_ERROR_INCOMPATIBLE_DRIVER";
    } break;

    case VK_ERROR_TOO_MANY_OBJECTS: {
        return "VK_ERROR_TOO_MANY_OBJECTS";
    } break;

    case VK_ERROR_FORMAT_NOT_SUPPORTED: {
        return "VK_ERROR_FORMAT_NOT_SUPPORTED";
    } break;

    case VK_ERROR_FRAGMENTED_POOL: {
        return "VK_ERROR_FRAGMENTED_POOL";
    } break;

    case VK_ERROR_UNKNOWN: {
        return "VK_ERROR_UNKNOWN";
    } break;

    case VK_ERROR_OUT_OF_POOL_MEMORY: {
        return "VK_ERROR_OUT_OF_POOL_MEMORY";
    } break;

    case VK_ERROR_INVALID_EXTERNAL_HANDLE: {
        return "VK_ERROR_INVALID_EXTERNAL_HANDLE";
    } break;

    case VK_ERROR_FRAGMENTATION: {
        return "VK_ERROR_FRAGMENTATION";
    } break;

    case VK_ERROR_INVALID_OPAQUE_CAPTURE_ADDRESS: {
        return "VK_ERROR_INVALID_OPAQUE_CAPTURE_ADDRESS";
    } break;

    case VK_PIPELINE_COMPILE_REQUIRED: {
        return "VK_PIPELINE_COMPILE_REQUIRED";
    } break;

    case VK_ERROR_SURFACE_LOST_KHR: {
        return "VK_ERROR_SURFACE_LOST_KHR";
    } break;

    case VK_ERROR_NATIVE_WINDOW_IN_USE_KHR: {
        return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
    } break;

    case VK_SUBOPTIMAL_KHR: {
        return "VK_SUBOPTIMAL_KHR";
    } break;

    case VK_ERROR_OUT_OF_DATE_KHR: {
        return "VK_ERROR_OUT_OF_DATE_KHR";
    } break;

    case VK_ERROR_INCOMPATIBLE_DISPLAY_KHR: {
        return "VK_ERROR_INCOMPATIBLE_DISPLAY_KHR";
    } break;

    case VK_ERROR_VALIDATION_FAILED_EXT: {
        return "VK_ERROR_VALIDATION_FAILED_EXT";
    } break;

    case VK_ERROR_INVALID_SHADER_NV: {
        return "VK_ERROR_INVALID_SHADER_NV";
    } break;

    case VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT: {
        return "VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT";
    } break;

    case VK_ERROR_NOT_PERMITTED: {
        return "VK_ERROR_NOT_PERMITTED";
    } break;

    case VK_ERROR_IMAGE_USAGE_NOT_SUPPORTED_KHR: {
        return "VK_ERROR_IMAGE_USAGE_NOT_SUPPORTED_KHR";
    } break;

    case VK_ERROR_VIDEO_PICTURE_LAYOUT_NOT_SUPPORTED_KHR: {
        return "VK_ERROR_VIDEO_PICTURE_LAYOUT_NOT_SUPPORTED_KHR";
    } break;

    case VK_ERROR_VIDEO_PROFILE_OPERATION_NOT_SUPPORTED_KHR: {
        return "VK_ERROR_VIDEO_PROFILE_OPERATION_NOT_SUPPORTED_KHR";
    } break;

    case VK_ERROR_VIDEO_PROFILE_FORMAT_NOT_SUPPORTED_KHR: {
        return "VK_ERROR_VIDEO_PROFILE_FORMAT_NOT_SUPPORTED_KHR";
    } break;

    case VK_ERROR_VIDEO_PROFILE_CODEC_NOT_SUPPORTED_KHR: {
        return "VK_ERROR_VIDEO_PROFILE_CODEC_NOT_SUPPORTED_KHR";
    } break;

    case VK_ERROR_VIDEO_STD_VERSION_NOT_SUPPORTED_KHR: {
        return "VK_ERROR_VIDEO_STD_VERSION_NOT_SUPPORTED_KHR";
    } break;

    case VK_ERROR_INVALID_DRM_FORMAT_MODIFIER_PLANE_LAYOUT_EXT: {
        return "VK_ERROR_INVALID_DRM_FORMAT_MODIFIER_PLANE_LAYOUT_EXT";
    } break;

#if defined(VK_EXT_present_timing)

    case VK_ERROR_PRESENT_TIMING_QUEUE_FULL_EXT: {
        return "VK_ERROR_PRESENT_TIMING_QUEUE_FULL_EXT";
    } break;

#endif

    case VK_THREAD_IDLE_KHR: {
        return "VK_THREAD_IDLE_KHR";
    } break;

    case VK_THREAD_DONE_KHR: {
        return "VK_THREAD_DONE_KHR";
    } break;

    case VK_OPERATION_DEFERRED_KHR: {
        return "VK_OPERATION_DEFERRED_KHR";
    } break;

    case VK_OPERATION_NOT_DEFERRED_KHR: {
        return "VK_OPERATION_NOT_DEFERRED_KHR";
    } break;

    case VK_ERROR_INVALID_VIDEO_STD_PARAMETERS_KHR: {
        return "VK_ERROR_INVALID_VIDEO_STD_PARAMETERS_KHR";
    } break;

    case VK_ERROR_COMPRESSION_EXHAUSTED_EXT: {
        return "VK_ERROR_COMPRESSION_EXHAUSTED_EXT";
    } break;

    case VK_INCOMPATIBLE_SHADER_BINARY_EXT: {
        return "VK_INCOMPATIBLE_SHADER_BINARY_EXT";
    } break;

    case VK_PIPELINE_BINARY_MISSING_KHR: {
        return "VK_PIPELINE_BINARY_MISSING_KHR";
    } break;

    case VK_ERROR_NOT_ENOUGH_SPACE_KHR: {
        return "VK_ERROR_NOT_ENOUGH_SPACE_KHR";
    } break;

    case VK_RESULT_MAX_ENUM: {
    } break;
    }

    return "VK_RESULT_UNKNOWN";
}

static void
VkCheckImpl(VkResult Result)
{
    ASSERT_ALWAYS(Result == VK_SUCCESS, "Vulkan error: %s", string_VkResult(Result));
}

#define VK_CHECK(res) VkCheckImpl(res)

static uint32_t
CbvOffset(uint32_t Offset)
{
    return ALIGN_UP(Offset, RhiState->PhysDevProps.limits.minUniformBufferOffsetAlignment);
}

static VkMemoryPropertyFlags
ConvertMemoryUsageIntoVkMemoryPropertyFlags(rhi_memory_usage Usage)
{
    switch (Usage) {
    case MemoryUsage_GpuOnly: {
        return VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    } break;

    case MemoryUsage_CpuToGpu: {
        return VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    } break;

    case MemoryUsage_CpuToGpuCached:
    case MemoryUsage_GpuToCpu: {
        return VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
               VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    } break;

    case MemoryUsage_Unknown: {
    } break;
    }

    DASSERT(false);

    return 0;
}

static VkFormat
ConvertVertexFormatIntoVkFormat(rhi_vertex_format Format)
{
    switch (Format) {
    case R32G32B32A32Float: {
        return VK_FORMAT_R32G32B32A32_SFLOAT;
    } break;

    case R32G32B32Float: {
        return VK_FORMAT_R32G32B32_SFLOAT;
    } break;

    case R32G32Float: {
        return VK_FORMAT_R32G32_SFLOAT;
    } break;

    case R32G32B32A32Uint: {
        return VK_FORMAT_R32G32B32A32_UINT;
    } break;

    case R32G32B32Uint: {
        return VK_FORMAT_R32G32B32_UINT;
    } break;

    case R32Uint: {
        return VK_FORMAT_R32_UINT;
    } break;
    }

    DASSERT(false);

    return (VkFormat)0;
}

static VkCullModeFlags
ConvertVulkanCullMode(rhi_pipeline_flags Flags)
{
    if (Flags & Pipeline_CullFront)
        return VK_CULL_MODE_FRONT_BIT;

    if (Flags & Pipeline_CullBack)
        return VK_CULL_MODE_BACK_BIT;

    return VK_CULL_MODE_NONE;
}

static VkFrontFace
ConvertVulkanFrontFace(rhi_pipeline_flags Flags)
{
    if (Flags & Pipeline_CW)
        return VK_FRONT_FACE_CLOCKWISE;
    else
        return VK_FRONT_FACE_COUNTER_CLOCKWISE;
}

static VkFilter
ConvertFilter(rhi_filter Filter)
{
    switch (Filter) {
    case FilterLinear: {
        return VK_FILTER_LINEAR;
    } break;

    case FilterNearest: {
        return VK_FILTER_NEAREST;
    } break;
    }

    DASSERT(false);

    return VkFilter{};
}

static VkSamplerAddressMode
ConvertSamplerAddressMode(rhi_sampler_address_mode AddressMode)
{
    switch (AddressMode) {
    case AddressRepeat: {
        return VK_SAMPLER_ADDRESS_MODE_REPEAT;
    } break;

    case AddressClampToEdge: {
        return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    } break;
    }

    DASSERT(false);

    return VkSamplerAddressMode{};
}

static VkVertexInputRate
ConvertVulkanInputRate(rhi_input_rate InputRate)
{
    switch (InputRate) {
    case PerInstance: {
        return VK_VERTEX_INPUT_RATE_INSTANCE;
    } break;

    case PerVertex: {
        return VK_VERTEX_INPUT_RATE_VERTEX;
    } break;
    }

    DASSERT(false);

    return (VkVertexInputRate)0;
}

static vulkan_texture_state_sync_info
VulkanTextureStateGetSyncInfo(rhi_texture_state State)
{
    vulkan_texture_state_sync_info Ret{};

    switch (State) {
    case TextureState_Undefined: {
        Ret.Stage = VK_PIPELINE_STAGE_2_NONE;
        Ret.Access = VK_ACCESS_2_NONE;
        Ret.Layout = VK_IMAGE_LAYOUT_UNDEFINED;
    } break;

    case TextureState_ColorTarget: {
        Ret.Stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        Ret.Access = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        Ret.Layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    } break;

    case TextureState_DepthTarget: {
        Ret.Stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        Ret.Access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        Ret.Layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    } break;

    case TextureState_ShaderRead: {
        Ret.Stage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;

        Ret.Access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        Ret.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    } break;

    case TextureState_Present: {
        Ret.Stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        Ret.Access = VK_ACCESS_2_NONE;
        Ret.Layout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    } break;

    case TextureState_TransferSrc: {
        Ret.Stage = VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_BLIT_BIT | VK_PIPELINE_STAGE_2_RESOLVE_BIT;
        Ret.Access = VK_ACCESS_2_TRANSFER_READ_BIT;
        Ret.Layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    } break;

    case TextureState_TransferDst: {
        Ret.Stage = VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_BLIT_BIT | VK_PIPELINE_STAGE_2_RESOLVE_BIT;
        Ret.Access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        Ret.Layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    } break;

    case TextureState_External: {
        Ret.Stage = VK_PIPELINE_STAGE_2_NONE;
        Ret.Access = VK_ACCESS_2_NONE;
        Ret.Layout = VK_IMAGE_LAYOUT_GENERAL;
    } break;

    default: {
        DASSERT(false);
    } break;
    }

    return Ret;
}

static VkFormat
ConvertTextureFormatIntoVkFormat(rhi_texture_format Format, VkImageAspectFlags* OutAspectMask)
{
    switch (Format) {
    case TextureFormatNone: {
        if (OutAspectMask)
            *OutAspectMask = 0;

        return VK_FORMAT_UNDEFINED;
    } break;

    case R8_UNORM: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_R8_UNORM;
    } break;

    case R16_Float: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_R16_SFLOAT;
    } break;

    case R16G16_Float: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_R16G16_SFLOAT;
    } break;

    case R16G16B16A16_Float: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_R16G16B16A16_SFLOAT;
    } break;

    case R32_Float: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_R32_SFLOAT;
    } break;

    case R32G32B32A32_Float: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_R32G32B32A32_SFLOAT;
    } break;

    case R8G8B8A8_UNORM: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_R8G8B8A8_UNORM;
    } break;

    case R8G8B8A8_sRGB: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_R8G8B8A8_SRGB;
    } break;

    case B8G8R8A8_UNORM: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_B8G8R8A8_UNORM;
    } break;

    case B8G8R8A8_sRGB: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_B8G8R8A8_SRGB;
    } break;

    case BC1_RGBA_UNORM: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    } break;

    case BC1_RGBA_sRGB: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_BC1_RGBA_SRGB_BLOCK;
    } break;

    case BC3_UNORM: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_BC3_UNORM_BLOCK;
    } break;

    case BC3_sRGB: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_BC3_SRGB_BLOCK;
    } break;

    case BC4_UNORM: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_BC4_UNORM_BLOCK;
    } break;

    case BC5_UNORM: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

        return VK_FORMAT_BC5_UNORM_BLOCK;
    } break;

    case D32_Float: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;

        return VK_FORMAT_D32_SFLOAT;
    } break;

    case D32_Float_S8_UINT: {
        if (OutAspectMask)
            *OutAspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;

        return VK_FORMAT_D32_SFLOAT_S8_UINT;
    } break;
    }

    DASSERT(false);

    return (VkFormat)0;
}

static rhi_texture_format
ConvertVkFormatIntoTextureFormat(VkFormat Format)
{
    switch (Format) {
    case VK_FORMAT_R8_UNORM: {
        return R8_UNORM;
    } break;

    case VK_FORMAT_R16_SFLOAT: {
        return R16_Float;
    } break;

    case VK_FORMAT_R16G16_SFLOAT: {
        return R16G16_Float;
    } break;

    case VK_FORMAT_R16G16B16A16_SFLOAT: {
        return R16G16B16A16_Float;
    } break;

    case VK_FORMAT_R32_SFLOAT: {
        return R32_Float;
    } break;

    case VK_FORMAT_R32G32B32A32_SFLOAT: {
        return R32G32B32A32_Float;
    } break;

    case VK_FORMAT_R8G8B8A8_UNORM: {
        return R8G8B8A8_UNORM;
    } break;

    case VK_FORMAT_R8G8B8A8_SRGB: {
        return R8G8B8A8_sRGB;
    } break;

    case VK_FORMAT_B8G8R8A8_UNORM: {
        return B8G8R8A8_UNORM;
    } break;

    case VK_FORMAT_B8G8R8A8_SRGB: {
        return B8G8R8A8_sRGB;
    } break;

    case VK_FORMAT_BC1_RGBA_UNORM_BLOCK: {
        return BC1_RGBA_UNORM;
    } break;

    case VK_FORMAT_BC1_RGBA_SRGB_BLOCK: {
        return BC1_RGBA_sRGB;
    } break;

    case VK_FORMAT_BC3_UNORM_BLOCK: {
        return BC3_UNORM;
    } break;

    case VK_FORMAT_BC3_SRGB_BLOCK: {
        return BC3_sRGB;
    } break;

    case VK_FORMAT_BC4_UNORM_BLOCK: {
        return BC4_UNORM;
    } break;

    case VK_FORMAT_BC5_UNORM_BLOCK: {
        return BC5_UNORM;
    } break;

    case VK_FORMAT_D32_SFLOAT: {
        return D32_Float;
    } break;

    case VK_FORMAT_D32_SFLOAT_S8_UINT: {
        return D32_Float_S8_UINT;
    } break;

    default: {
    } break;
    }

    DASSERT(false);

    return TextureFormatNone;
}

static VkImageUsageFlags
ConvertTextureUsageToVkImageUsageFlags(rhi_texture_usage Usage)
{
    VkImageUsageFlags Flags = 0;

    if (Usage & TextureUsage_ShaderSampled) {
        Flags |= VK_IMAGE_USAGE_SAMPLED_BIT;
    }

    if (Usage & TextureUsage_ColorTarget) {
        Flags |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    }

    if (Usage & TextureUsage_DepthStencil) {
        Flags |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    }

    if (Usage & TextureUsage_TransferSrc) {
        Flags |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    }

    if (Usage & TextureUsage_TransferDst) {
        Flags |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    }

    if (Usage & TextureUsage_Storage) {
        Flags |= VK_IMAGE_USAGE_STORAGE_BIT;
    }

    if (Usage & TextureUsage_Present) {
    }

    return Flags;
}

static uint32_t
GetVertexFormatSize(rhi_vertex_format Format)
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

#if RHI_NAMES

static void
VulkanNameHandle(VkObjectType Type, uint64_t Handle, const char* Name)
{
    if (!RhiState->Procs.vkSetDebugUtilsObjectNameEXT)
        return;

    VkDebugUtilsObjectNameInfoEXT NameInfo{};
    NameInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT;
    NameInfo.objectType = Type;
    NameInfo.objectHandle = Handle;
    NameInfo.pObjectName = Name;

    vkSetDebugUtilsObjectNameEXT(RhiState->Dev, &NameInfo);
}

#else

#define VulkanNameHandle(type, handle, name) ((void)0)

#endif

static uint32_t
VulkanFindMemoryTypeIndex(VkMemoryRequirements MemRequirements, VkMemoryPropertyFlags Properties)
{
    VkMemoryPropertyFlags Required = Properties & ~VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    uint32_t Fallback = UINT32_MAX;

    for (uint32_t i = 0; i < RhiState->PhysDevMemProps.memoryTypeCount; ++i) {
        if (!(MemRequirements.memoryTypeBits & (1u << i)))
            continue;

        VkMemoryPropertyFlags Flags = RhiState->PhysDevMemProps.memoryTypes[i].propertyFlags;
        if ((Flags & Required) != Required)
            continue;

        if ((Flags & Properties) == Properties)
            return i;

        if (Fallback == UINT32_MAX)
            Fallback = i;
    }

    if (Fallback != UINT32_MAX)
        return Fallback;

    ASSERT_ALWAYS(false, "no Vulkan memory type matches flags 0x%x", Properties);

    return 0;
}

static vulkan_device_queue*
GetDeviceQueue(rhi_queue_type QueueType)
{
    switch (QueueType) {
    case QueueType_Graphics: {
        return &RhiState->GraphicsQueue;
    } break;

    case QueueType_Transfer: {
    } break;
    }

    DASSERT(false);

    return 0;
}

#if RHI_VALIDATIONS
static void
VulkanLogToFile(const char* Message)
{
    FILE* File = fopen("vk.log", (RhiState->Flags & State_LogInitialized) ? "a" : "w");
    RhiState->Flags |= State_LogInitialized;

    if (File) {
        fprintf(File, "%s\n", Message);
        fclose(File);
    }
}

static VkBool32
DebugMessengerCallback(VkDebugUtilsMessageSeverityFlagBitsEXT MessageSeverity,
                       VkDebugUtilsMessageTypeFlagsEXT MessageType,
                       const VkDebugUtilsMessengerCallbackDataEXT* CallbackData, void* UserData)
{
    if (MessageSeverity == VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT ||
        MessageSeverity == VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        VulkanLogToFile(CallbackData->pMessage);
    }

    switch (MessageSeverity) {
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT: {
        LOG("%s", CallbackData->pMessage);
        ASSERT_ALWAYS(false);
    } break;

    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT: {
        LOG("%s", CallbackData->pMessage);
    } break;

    default: {
        LOG("%s", CallbackData->pMessage);
    } break;
    }

    return VK_FALSE;
}
#endif

static VkSemaphore
VulkanCreateTimelineSemaphore(uint64_t InitialValue)
{
    VkSemaphoreTypeCreateInfo TimelineCreateInfo{};
    TimelineCreateInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    TimelineCreateInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    TimelineCreateInfo.initialValue = InitialValue;

    VkSemaphoreCreateInfo SemaphoreCreateInfo{};
    SemaphoreCreateInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    SemaphoreCreateInfo.pNext = &TimelineCreateInfo;

    VkSemaphore Semaphore;
    VK_CHECK(vkCreateSemaphore(RhiState->Dev, &SemaphoreCreateInfo, RhiState->vkAlloc, &Semaphore));

    return Semaphore;
}

static void
VulkanWaitTimelineSemaphore(VkSemaphore Timeline, uint64_t WaitValue)
{
    VkSemaphoreWaitInfo WaitInfo{};
    WaitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    WaitInfo.pNext = NULL;
    WaitInfo.flags = 0;
    WaitInfo.semaphoreCount = 1;
    WaitInfo.pSemaphores = &Timeline;
    WaitInfo.pValues = &WaitValue;

    VK_CHECK(vkWaitSemaphores(RhiState->Dev, &WaitInfo, UINT64_MAX));
}

static void
RhiWaitCmdList(rhi_cmdlist Cmd)
{
    DASSERT(!(RhiState->Flags & State_FrameRecording), "submit commands before waiting for readback or destruction");
    DASSERT(Cmd && (Cmd->Flags & VulkanFlag_Used), "invalid command list");

    VulkanWaitTimelineSemaphore(GetDeviceQueue(Cmd->QueueType)->Timeline, Cmd->CompletionValue);
}

static int
RhiExportCmdListFence(rhi_cmdlist Cmd)
{
    DASSERT(!(RhiState->Flags & State_FrameRecording), "submit commands before exporting their fence");
    DASSERT(Cmd && (Cmd->Flags & VulkanFlag_Used), "invalid command list");

    if (!RhiState->ExportFence) {
        RhiWaitCmdList(Cmd);
        return -1;
    }

    VK_CHECK(vkQueueSubmit(GetDeviceQueue(Cmd->QueueType)->Queue, 0, nullptr, RhiState->ExportFence));

    VkFenceGetFdInfoKHR FdInfo{};
    FdInfo.sType = VK_STRUCTURE_TYPE_FENCE_GET_FD_INFO_KHR;
    FdInfo.fence = RhiState->ExportFence;
    FdInfo.handleType = VK_EXTERNAL_FENCE_HANDLE_TYPE_SYNC_FD_BIT;

    int Fd = -1;
    VK_CHECK(RhiState->Procs.vkGetFenceFdKHR(RhiState->Dev, &FdInfo, &Fd));

    return Fd;
}

static uint32_t
RhiGetConstantBufferOffsetAlignment()
{
    return RhiState->PhysDevProps.limits.minUniformBufferOffsetAlignment;
}

static uint32_t
RhiGetOptimalBufferCopyOffsetAlignment()
{
    return RhiState->PhysDevProps.limits.optimalBufferCopyOffsetAlignment;
}

static void
RhiCmdBeginMarker(rhi_cmdlist Cmd, const char* Name)
{
    if (!Name)
        return;

    if (!RhiState->Procs.vkCmdBeginDebugUtilsLabelEXT)
        return;

    VkDebugUtilsLabelEXT Label{};
    Label.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
    Label.pLabelName = Name;

    vkCmdBeginDebugUtilsLabelEXT(Cmd->Cmdbuf, &Label);
}

static void
RhiCmdEndMarker(rhi_cmdlist Cmd)
{
    if (!RhiState->Procs.vkCmdEndDebugUtilsLabelEXT)
        return;

    vkCmdEndDebugUtilsLabelEXT(Cmd->Cmdbuf);
}

static rhi_sampler
RhiCreateSampler(const char* Name, rhi_filter MinFilter, rhi_filter MagFilter, rhi_sampler_address_mode AddressModeU,
                 rhi_sampler_address_mode AddressModeV, rhi_sampler_address_mode AddressModeW, uint32_t MaxAnisotropy)
{
    rhi_sampler_data* Sampler = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.SamplersCount; ++i) {
        if (!(RhiState->Samplers[i].Flags & VulkanFlag_Used)) {
            Sampler = &RhiState->Samplers[i];
            break;
        }
    }

    DASSERT(Sampler, "vulkan sampler pool exhausted");

    memset(Sampler, 0, sizeof(*Sampler));
    Sampler->Flags = VulkanFlag_Used;

    VkSamplerCreateInfo CreateInfo{};
    CreateInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    CreateInfo.magFilter = ConvertFilter(MagFilter);
    CreateInfo.minFilter = ConvertFilter(MinFilter);
    CreateInfo.mipmapMode = MinFilter == FilterLinear ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    CreateInfo.addressModeU = ConvertSamplerAddressMode(AddressModeU);
    CreateInfo.addressModeV = ConvertSamplerAddressMode(AddressModeV);
    CreateInfo.addressModeW = ConvertSamplerAddressMode(AddressModeW);
    CreateInfo.mipLodBias = 0.f;

    bool Anisotropic = (MinFilter == FilterLinear && MagFilter == FilterLinear) && MaxAnisotropy > 1 &&
        (RhiState->Flags & State_SamplerAnisotropy);

    float AnisoLimit = (float)MaxAnisotropy;
    if (AnisoLimit > RhiState->PhysDevProps.limits.maxSamplerAnisotropy)
        AnisoLimit = RhiState->PhysDevProps.limits.maxSamplerAnisotropy;

    CreateInfo.anisotropyEnable = Anisotropic;
    CreateInfo.maxAnisotropy = Anisotropic ? AnisoLimit : 1.f;
    CreateInfo.minLod = 0.f;
    CreateInfo.maxLod = VK_LOD_CLAMP_NONE;

    VK_CHECK(vkCreateSampler(RhiState->Dev, &CreateInfo, RhiState->vkAlloc, &Sampler->Sampler));

    VulkanNameHandle(VK_OBJECT_TYPE_SAMPLER, (uint64_t)Sampler->Sampler, Name);

    return Sampler;
}

static void
RhiDestroySampler(rhi_sampler Sampler)
{
    vkDestroySampler(RhiState->Dev, Sampler->Sampler, RhiState->vkAlloc);
    *Sampler = rhi_sampler_data{};
}

static bool
VulkanHasDeviceExtensions(alloc* Scratch, const char** Required, uint32_t RequiredCount)
{
    uint8_t* Mark = Scratch->At;
    uint32_t Count = 0;
    VK_CHECK(vkEnumerateDeviceExtensionProperties(RhiState->PhysDev, nullptr, &Count, nullptr));

    VkExtensionProperties* Properties = PUSH_ALLOC(Scratch, VkExtensionProperties, Count);
    VK_CHECK(vkEnumerateDeviceExtensionProperties(RhiState->PhysDev, nullptr, &Count, Properties));

    bool Available = true;

    for (uint32_t i = 0; i < RequiredCount; ++i) {
        bool Found = false;

        for (uint32_t j = 0; j < Count; ++j)
            Found |= !strcmp(Required[i], Properties[j].extensionName);

        Available &= Found;
    }

    Scratch->At = Mark;

    return Available;
}
