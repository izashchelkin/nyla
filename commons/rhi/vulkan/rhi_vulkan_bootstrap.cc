static bool
VulkanDrmPrimary(VkPhysicalDevice PhysDev, VkExtensionProperties* PhysDevExtensions, uint32_t PhysDevExtensionsCount,
                 uint32_t* Major, uint32_t* Minor)
{
    bool HasDrm = false;

    for (uint32_t i = 0; i < PhysDevExtensionsCount; ++i) {
        if (strcmp(PhysDevExtensions[i].extensionName, VK_EXT_PHYSICAL_DEVICE_DRM_EXTENSION_NAME) == 0) {
            HasDrm = true;
            break;
        }
    }

    if (!HasDrm)
        return false;

    VkPhysicalDeviceDrmPropertiesEXT Drm{};
    Drm.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRM_PROPERTIES_EXT;

    VkPhysicalDeviceProperties2 Props{};
    Props.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    Props.pNext = &Drm;
    RhiState->Procs.vkGetPhysicalDeviceProperties2(PhysDev, &Props);
    if (!Drm.hasPrimary)
        return false;

    *Major = (uint32_t)Drm.primaryMajor;
    *Minor = (uint32_t)Drm.primaryMinor;

    return true;
}

static bool
VulkanDrivesDisplay(VkPhysicalDevice PhysDev, VkExtensionProperties* PhysDevExtensions, uint32_t PhysDevExtensionsCount)
{
    uint32_t Major = 0;
    uint32_t Minor = 0;
    if (!VulkanDrmPrimary(PhysDev, PhysDevExtensions, PhysDevExtensionsCount, &Major, &Minor))
        return false;

    char CardPath[64];
    snprintf(CardPath, sizeof(CardPath), "/sys/dev/char/%u:%u", Major, Minor);

    DIR* Directory = opendir(CardPath);
    if (!Directory)
        return false;

    bool Connected = false;

    while (dirent* Entry = readdir(Directory)) {
        if (strncmp(Entry->d_name, "card", 4) != 0)
            continue;

        char StatusPath[512];
        snprintf(StatusPath, sizeof(StatusPath), "%s/%s/status", CardPath, Entry->d_name);

        int File = open(StatusPath, O_RDONLY | O_CLOEXEC);
        if (File < 0)
            continue;

        char Status[16]{};
        read(File, Status, sizeof(Status) - 1);
        close(File);

        if (strncmp(Status, "connected", 9) == 0) {
            Connected = true;
            break;
        }
    }

    closedir(Directory);

    return Connected;
}

static bool
VulkanDetectTextureExport(alloc* Scratch, const char** Extensions, uint32_t* ExtensionCount)
{
    const char* Required[] = {VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME, VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME,
                              VK_EXT_IMAGE_DRM_FORMAT_MODIFIER_EXTENSION_NAME,
                              VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME};
    if (!RhiState->DrmDevice || !VulkanHasDeviceExtensions(Scratch, Required, COUNT(Required)))
        return false;

    for (uint32_t i = 0; i < COUNT(Required); ++i)
        Extensions[(*ExtensionCount)++] = Required[i];

    return true;
}

static bool
VulkanDetectFenceExport(alloc* Scratch, const char** Extensions, uint32_t* ExtensionCount)
{
    const char* Required[] = {VK_KHR_EXTERNAL_FENCE_FD_EXTENSION_NAME};
    if (!VulkanHasDeviceExtensions(Scratch, Required, COUNT(Required)))
        return false;

    VkPhysicalDeviceExternalFenceInfo Info{};
    Info.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_FENCE_INFO;
    Info.handleType = VK_EXTERNAL_FENCE_HANDLE_TYPE_SYNC_FD_BIT;

    VkExternalFenceProperties Properties{};
    Properties.sType = VK_STRUCTURE_TYPE_EXTERNAL_FENCE_PROPERTIES;
    RhiState->Procs.vkGetPhysicalDeviceExternalFenceProperties(RhiState->PhysDev, &Info, &Properties);
    if (!(Properties.externalFenceFeatures & VK_EXTERNAL_FENCE_FEATURE_EXPORTABLE_BIT))
        return false;

    Extensions[(*ExtensionCount)++] = Required[0];

    return true;
}

static void
TryChoosePhysDev(alloc* Scratch, bool DisplayOnly, bool DiscreteOnly, VkPhysicalDevice* PhysicalDevices,
                 uint32_t PhysicalDevicesCount, const char** DeviceExtensions, uint32_t DeviceExtensionsCount)
{
    for (uint32_t Idevice = 0; Idevice < PhysicalDevicesCount; ++Idevice) {
        VkPhysicalDevice PhysDev = PhysicalDevices[Idevice];

        VkPhysicalDeviceProperties PhysDevProps;
        vkGetPhysicalDeviceProperties(PhysDev, &PhysDevProps);
        if (PhysDevProps.apiVersion < VK_API_VERSION_1_3) {
            LOG("Skipped device: Vulkan 1.3 is required");
            continue;
        }

        if (DiscreteOnly && PhysDevProps.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
            DLOG("Skipped device: non discrete GPU");
            continue;
        }

        VkPhysicalDeviceMemoryProperties PhysDevMemProps;
        vkGetPhysicalDeviceMemoryProperties(PhysDev, &PhysDevMemProps);

        uint32_t PhysDevExtensionsCount;
        vkEnumerateDeviceExtensionProperties(PhysDev, nullptr, &PhysDevExtensionsCount, nullptr);

        VkExtensionProperties* PhysDevExtensions = PUSH_ALLOC(Scratch, VkExtensionProperties, PhysDevExtensionsCount);
        vkEnumerateDeviceExtensionProperties(PhysDev, nullptr, &PhysDevExtensionsCount, PhysDevExtensions);
        if (DisplayOnly && !VulkanDrivesDisplay(PhysDev, PhysDevExtensions, PhysDevExtensionsCount)) {
            DLOG("Skipped device: no connected display");
            continue;
        }

        uint32_t MissingExtensionsCount = DeviceExtensionsCount;

        for (uint32_t i = 0; i < PhysDevExtensionsCount; ++i) {
            for (uint32_t j = 0; j < DeviceExtensionsCount; ++j) {
                if (strcmp(PhysDevExtensions[i].extensionName, DeviceExtensions[j]) == 0) {
                    DLOG("Found device extension: %s", DeviceExtensions[j]);
                    --MissingExtensionsCount;

                    if (MissingExtensionsCount == 0)
                        break;
                }
            }

            if (MissingExtensionsCount == 0)
                break;
        }

        if (MissingExtensionsCount > 0) {
            LOG("Skipped device: missing extensions %d", MissingExtensionsCount);

            for (uint32_t i = 0; i < DeviceExtensionsCount; ++i) {
                bool Found = false;

                for (uint32_t j = 0; j < PhysDevExtensionsCount; ++j) {
                    if (strcmp(PhysDevExtensions[j].extensionName, DeviceExtensions[i]) == 0) {
                        Found = true;
                        break;
                    }
                }

                if (!Found) {
                    LOG("    %s", DeviceExtensions[i]);
                }
            }

            continue;
        }

        if (PhysDevProps.limits.maxImageDimension2D < RHI_MAX_TEXTURE_SIZE) {
            LOG("Skipped device: 2D textures limited to %u", PhysDevProps.limits.maxImageDimension2D);
            continue;
        }

        uint32_t QueueFamiliesCount;
        vkGetPhysicalDeviceQueueFamilyProperties(PhysDev, &QueueFamiliesCount, nullptr);

        VkQueueFamilyProperties* QueueFamilies = PUSH_ALLOC(Scratch, VkQueueFamilyProperties, QueueFamiliesCount);
        vkGetPhysicalDeviceQueueFamilyProperties(PhysDev, &QueueFamiliesCount, QueueFamilies);

        uint32_t GraphicsQueueIndex = UINT32_MAX;

        for (size_t i = 0; i < QueueFamiliesCount; ++i) {
            VkQueueFamilyProperties* QueueFamily = &QueueFamilies[i];
            if (QueueFamily->queueCount && (QueueFamily->queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) ==
                                               (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) {
                GraphicsQueueIndex = i;
                break;
            }
        }

        if (GraphicsQueueIndex == UINT32_MAX) {
            LOG("Skipped device: no graphics/compute queue");
            continue;
        }

        RhiState->PhysDev = PhysDev;
        RhiState->PhysDevProps = PhysDevProps;
        RhiState->PhysDevMemProps = PhysDevMemProps;
        RhiState->DrmDevice =
            VulkanDrmPrimary(PhysDev, PhysDevExtensions, PhysDevExtensionsCount, &RhiState->DrmMajor, &RhiState->DrmMinor);

        RhiState->GraphicsQueue.QueueFamilyIndex = GraphicsQueueIndex;
        RhiState->GpuTimestampBits = QueueFamilies[GraphicsQueueIndex].timestampValidBits;
        break;
    }
}

static void
RhiBootstrap(alloc* Scratch, rhi_init_desc* Config)
{
    DASSERT(!RhiState && Config);

    uint8_t* ScratchMark = Scratch->At;

    RhiState = PUSH_ALLOC(&PermanentAlloc, rhi_state, 1);
    ASSERT_ALWAYS(VulkanLoadGlobalProcs(), "Vulkan loader is unavailable");

    RhiState->ClearColor[3] = 1.0f;
    RhiState->Limits = Config->Limits;
    RhiState->PreserveOutput = Config->PreserveOutput;

    RhiState->CmdLists = PUSH_ALLOC(&PermanentAlloc, rhi_cmdlist_data, RhiState->Limits.CmdListsCount);
    RhiState->Buffers = PUSH_ALLOC(&PermanentAlloc, rhi_buffer_data, RhiState->Limits.BuffersCount);
    RhiState->ConstantBufferViews = PUSH_ALLOC(&PermanentAlloc, rhi_buffer_view_data, RhiState->Limits.ConstantBufferViewsCount);
    RhiState->Textures = PUSH_ALLOC(&PermanentAlloc, rhi_texture_data, RhiState->Limits.TexturesCount);
    RhiState->Heaps = PUSH_ALLOC(&PermanentAlloc, rhi_heap_data, RhiState->Limits.HeapsCount);
    RhiState->SampledTextureViews = PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, RhiState->Limits.SampledTextureViewsCount);
    RhiState->DepthStencilViews = PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, RhiState->Limits.DepthStencilViewsCount);
    RhiState->RenderTargetViews = PUSH_ALLOC(&PermanentAlloc, rhi_texture_view_data, RhiState->Limits.RenderTargetViewsCount);
    RhiState->Samplers = PUSH_ALLOC(&PermanentAlloc, rhi_sampler_data, RhiState->Limits.SamplersCount);
    RhiState->GraphicsPipelines =
        PUSH_ALLOC(&PermanentAlloc, rhi_graphics_pipeline_data, RhiState->Limits.GraphicsPipelinesCount);

    RhiState->Shaders = PUSH_ALLOC(&PermanentAlloc, rhi_shader_data, RhiState->Limits.ShadersCount);
    RhiState->ComputePipelines = PUSH_ALLOC(&PermanentAlloc, rhi_compute_pipeline_data, RhiState->Limits.ComputePipelinesCount);
    RhiState->AccelerationStructures =
        PUSH_ALLOC(&PermanentAlloc, rhi_acceleration_structure_data, RhiState->Limits.AccelerationStructuresCount);

    VkApplicationInfo AppInfo{};
    AppInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    AppInfo.pApplicationName = "nyla";
    AppInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    AppInfo.pEngineName = "nyla";
    AppInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    AppInfo.apiVersion = VK_API_VERSION_1_3;

    const char** EnabledInstanceExtensions = PUSH_ALLOC(Scratch, const char*, 8);

    uint32_t EnabledInstanceExtensionsCount = 0;

    const char** EnabledInstanceLayers = PUSH_ALLOC(Scratch, const char*, 1);

    uint32_t EnabledInstanceLayersCount = 0;

#if RHI_VALIDATIONS
    EnabledInstanceLayers[EnabledInstanceLayersCount++] = "VK_LAYER_KHRONOS_validation";
#endif

#if RHI_VALIDATIONS
    VkValidationFeaturesEXT ValidationFeatures{};
    ValidationFeatures.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT;

    VkValidationFeatureEnableEXT EnabledValidation = VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
    ValidationFeatures.enabledValidationFeatureCount = 1;
    ValidationFeatures.pEnabledValidationFeatures = &EnabledValidation;
    ValidationFeatures.disabledValidationFeatureCount = 0;
    ValidationFeatures.pDisabledValidationFeatures = nullptr;

    VkDebugUtilsMessengerCreateInfoEXT DebugMessengerCreateInfo{};
    DebugMessengerCreateInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    DebugMessengerCreateInfo.pNext = &ValidationFeatures;
    DebugMessengerCreateInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
                                               VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                               VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;

    DebugMessengerCreateInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                                           VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                           VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;

    DebugMessengerCreateInfo.pfnUserCallback = DebugMessengerCallback;
    DebugMessengerCreateInfo.pUserData = nullptr;
#endif

#ifndef NDEBUG
    uint32_t InstanceExtensionsCount;
    vkEnumerateInstanceExtensionProperties(nullptr, &InstanceExtensionsCount, nullptr);

    VkExtensionProperties* InstanceExtensions = PUSH_ALLOC(Scratch, VkExtensionProperties, InstanceExtensionsCount);
    vkEnumerateInstanceExtensionProperties(nullptr, &InstanceExtensionsCount, InstanceExtensions);

    LOG("\n%" PRIu32 " Instance Extensions available", InstanceExtensionsCount);

    for (uint32_t i = 0; i < InstanceExtensionsCount; ++i) {
        LOG("%s", InstanceExtensions[i].extensionName);
    }

    uint32_t InstanceLayersCount;
    vkEnumerateInstanceLayerProperties(&InstanceLayersCount, nullptr);

    VkLayerProperties* InstanceLayers = PUSH_ALLOC(Scratch, VkLayerProperties, InstanceLayersCount);
    vkEnumerateInstanceLayerProperties(&InstanceLayersCount, InstanceLayers);

    LOG("\n%" PRIu32 " Layers available", InstanceLayersCount);

    for (uint32_t i = 0; i < InstanceLayersCount; ++i) {
        VkLayerProperties* Layer = &InstanceLayers[i];
        LOG("    %s", Layer->layerName);

        uint32_t LayerExtensionsCount;
        vkEnumerateInstanceExtensionProperties(Layer->layerName, &LayerExtensionsCount, nullptr);

        VkExtensionProperties* LayerExtensions = PUSH_ALLOC(Scratch, VkExtensionProperties, LayerExtensionsCount);
        vkEnumerateInstanceExtensionProperties(Layer->layerName, &LayerExtensionsCount, LayerExtensions);

        for (uint32_t j = 0; j < LayerExtensionsCount; j++) {
            LOG("        %s", LayerExtensions[j].extensionName);
        }
    }
#endif

    VkInstanceCreateInfo InstanceCreateInfo{};
    InstanceCreateInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    InstanceCreateInfo.pApplicationInfo = &AppInfo;

#if RHI_VALIDATIONS
    InstanceCreateInfo.pNext = &DebugMessengerCreateInfo;
#endif

#if RHI_VALIDATIONS || RHI_NAMES
    EnabledInstanceExtensions[EnabledInstanceExtensionsCount++] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
#endif

#if RHI_VALIDATIONS
    EnabledInstanceExtensions[EnabledInstanceExtensionsCount++] = VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME;
#endif

    InstanceCreateInfo.enabledLayerCount = EnabledInstanceLayersCount;
    InstanceCreateInfo.ppEnabledLayerNames = EnabledInstanceLayers;
    InstanceCreateInfo.enabledExtensionCount = EnabledInstanceExtensionsCount;
    InstanceCreateInfo.ppEnabledExtensionNames = EnabledInstanceExtensions;

    VK_CHECK(vkCreateInstance(&InstanceCreateInfo, RhiState->vkAlloc, &RhiState->Instance));
    VulkanLoadInstanceProcs(RhiState->Instance);

#if RHI_VALIDATIONS
    DebugMessengerCreateInfo.pNext = nullptr;
    VK_CHECK(vkCreateDebugUtilsMessengerEXT(RhiState->Instance, &DebugMessengerCreateInfo, RhiState->vkAlloc, &RhiState->DebugMessenger));
#endif

    uint32_t PhysicalDevicesCount = 0;
    VK_CHECK(vkEnumeratePhysicalDevices(RhiState->Instance, &PhysicalDevicesCount, nullptr));

    VkPhysicalDevice* PhysicalDevices = PUSH_ALLOC(Scratch, VkPhysicalDevice, PhysicalDevicesCount);
    VK_CHECK(vkEnumeratePhysicalDevices(RhiState->Instance, &PhysicalDevicesCount, PhysicalDevices));

    const char** DeviceExtensions = PUSH_ALLOC(Scratch, const char*, 16);

    uint32_t DeviceExtensionsCount = 0;

#if 0
    DeviceExtensions[DeviceExtensionsCount++] = VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME;
#endif

    TryChoosePhysDev(Scratch, true, true, PhysicalDevices, PhysicalDevicesCount, DeviceExtensions,
                     DeviceExtensionsCount);

    if (!RhiState->PhysDev)
        TryChoosePhysDev(Scratch, true, false, PhysicalDevices, PhysicalDevicesCount, DeviceExtensions,
                         DeviceExtensionsCount);

    if (!RhiState->PhysDev)
        TryChoosePhysDev(Scratch, false, true, PhysicalDevices, PhysicalDevicesCount, DeviceExtensions,
                         DeviceExtensionsCount);

    if (!RhiState->PhysDev)
        TryChoosePhysDev(Scratch, false, false, PhysicalDevices, PhysicalDevicesCount, DeviceExtensions,
                         DeviceExtensionsCount);

    ASSERT_ALWAYS(RhiState->PhysDev);

    DLOG("Picked device: %s", RhiState->PhysDevProps.deviceName);
    RhiState->Capabilities.Flags |= Capability_Compute;

    if (Config->EnableRayTracing && DeviceGetGraphicsLimits().RayQuery)
        VulkanDetectRayQuery(Scratch, DeviceExtensions, &DeviceExtensionsCount);

    VkDeviceQueueCreateInfo QueueCreateInfo{};
    QueueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    QueueCreateInfo.queueFamilyIndex = RhiState->GraphicsQueue.QueueFamilyIndex;
    QueueCreateInfo.queueCount = 1;

    float QueuePriority = 1.f;
    QueueCreateInfo.pQueuePriorities = &QueuePriority;

    VkPhysicalDeviceVulkan13Features V13{};
    V13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    V13.shaderDemoteToHelperInvocation = true;
    V13.synchronization2 = true;
    V13.dynamicRendering = true;

    VkPhysicalDeviceVulkan12Features V12{};
    V12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    V12.pNext = &V13;
    V12.shaderSampledImageArrayNonUniformIndexing = true;
    V12.descriptorBindingSampledImageUpdateAfterBind = true;
    V12.descriptorBindingPartiallyBound = true;
    V12.runtimeDescriptorArray = true;
    V12.timelineSemaphore = true;
    V12.bufferDeviceAddress = (RhiState->Capabilities.Flags & Capability_RayQuery) != 0;

    VkPhysicalDeviceVulkan11Features V11{};
    V11.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
    V11.pNext = &V12;

    VkPhysicalDeviceFeatures PhysDevFeatures{};
    vkGetPhysicalDeviceFeatures(RhiState->PhysDev, &PhysDevFeatures);

    RhiState->Flags &= ~(State_SamplerAnisotropy | State_DualSourceBlend);

    if (PhysDevFeatures.samplerAnisotropy)
        RhiState->Flags |= State_SamplerAnisotropy;

    if (PhysDevFeatures.dualSrcBlend)
        RhiState->Flags |= State_DualSourceBlend;

    VkPhysicalDeviceFeatures2 Features{};
    Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    Features.pNext = &V11;
    if (VulkanDetectTextureExport(Scratch, DeviceExtensions, &DeviceExtensionsCount))
        RhiState->Capabilities.Flags |= Capability_ExportTexture;
    bool ExportFence = VulkanDetectFenceExport(Scratch, DeviceExtensions, &DeviceExtensionsCount);
    Features.features = VkPhysicalDeviceFeatures{};
    Features.features.samplerAnisotropy = (RhiState->Flags & State_SamplerAnisotropy) != 0;
    Features.features.dualSrcBlend = (RhiState->Flags & State_DualSourceBlend) != 0;
    Features.features.textureCompressionBC = PhysDevFeatures.textureCompressionBC;

    VkPhysicalDeviceRayQueryFeaturesKHR RayQuery{};
    RayQuery.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;
    RayQuery.rayQuery = (RhiState->Capabilities.Flags & Capability_RayQuery) != 0;
    RayQuery.pNext = Features.pNext;

    VkPhysicalDeviceAccelerationStructureFeaturesKHR Acceleration{};
    Acceleration.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
    Acceleration.accelerationStructure = (RhiState->Capabilities.Flags & Capability_RayQuery) != 0;
    Acceleration.pNext = &RayQuery;

    if (RhiState->Capabilities.Flags & Capability_RayQuery)
        Features.pNext = &Acceleration;

    VkDeviceCreateInfo DeviceCreateInfo{};
    DeviceCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    DeviceCreateInfo.pNext = &Features;
    DeviceCreateInfo.queueCreateInfoCount = 1;
    DeviceCreateInfo.pQueueCreateInfos = &QueueCreateInfo;
    DeviceCreateInfo.enabledExtensionCount = DeviceExtensionsCount;
    DeviceCreateInfo.ppEnabledExtensionNames = DeviceExtensions;

    VK_CHECK(vkCreateDevice(RhiState->PhysDev, &DeviceCreateInfo, RhiState->vkAlloc, &RhiState->Dev));
    VulkanLoadDeviceProcs(RhiState->Dev);
    DASSERT(!(RhiState->Capabilities.Flags & Capability_RayQuery) ||
            (RhiState->Procs.vkCreateAccelerationStructureKHR && RhiState->Procs.vkDestroyAccelerationStructureKHR &&
             RhiState->Procs.vkGetAccelerationStructureBuildSizesKHR &&
             RhiState->Procs.vkGetAccelerationStructureDeviceAddressKHR &&
             RhiState->Procs.vkCmdBuildAccelerationStructuresKHR));

    vkGetDeviceQueue(RhiState->Dev, RhiState->GraphicsQueue.QueueFamilyIndex, 0, &RhiState->GraphicsQueue.Queue);

    if (RhiState->GpuTimestampBits && RhiState->PhysDevProps.limits.timestampPeriod > 0) {
        VkQueryPoolCreateInfo QueryInfo{};
        QueryInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        QueryInfo.queryType = VK_QUERY_TYPE_TIMESTAMP;
        QueryInfo.queryCount = GPU_TIMESTAMP_COUNT;
        VK_CHECK(RhiState->Procs.vkCreateQueryPool(RhiState->Dev, &QueryInfo, RhiState->vkAlloc, &RhiState->GpuTimestamps));
    }

    {

        VkCommandPoolCreateInfo CommandPoolCreateInfo{};
        CommandPoolCreateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        CommandPoolCreateInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        CommandPoolCreateInfo.queueFamilyIndex = RhiState->GraphicsQueue.QueueFamilyIndex;

        VK_CHECK(vkCreateCommandPool(RhiState->Dev, &CommandPoolCreateInfo, RhiState->vkAlloc, &RhiState->GraphicsQueue.CmdPool));

        RhiState->GraphicsQueue.Timeline = VulkanCreateTimelineSemaphore(0);
        RhiState->GraphicsQueue.TimelineNext = 1;

        RhiState->GraphicsQueue.Cmd = RhiCreateCmdList("Graphics Command List", QueueType_Graphics);

        if (ExportFence) {
            VkExportFenceCreateInfo Export{};
            Export.sType = VK_STRUCTURE_TYPE_EXPORT_FENCE_CREATE_INFO;
            Export.handleTypes = VK_EXTERNAL_FENCE_HANDLE_TYPE_SYNC_FD_BIT;

            VkFenceCreateInfo FenceCreateInfo{};
            FenceCreateInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
            FenceCreateInfo.pNext = &Export;
            VK_CHECK(RhiState->Procs.vkCreateFence(RhiState->Dev, &FenceCreateInfo, RhiState->vkAlloc, &RhiState->ExportFence));
        }
    }

    {
        VkDescriptorPoolSize* DescriptorPoolSizes = PUSH_ALLOC(Scratch, VkDescriptorPoolSize, 4);
        uint32_t DescriptorPoolSizesCount = 0;

        DescriptorPoolSizes[DescriptorPoolSizesCount].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        DescriptorPoolSizes[DescriptorPoolSizesCount].descriptorCount = 16;
        ++DescriptorPoolSizesCount;

        DescriptorPoolSizes[DescriptorPoolSizesCount].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        DescriptorPoolSizes[DescriptorPoolSizesCount].descriptorCount = 16;
        ++DescriptorPoolSizesCount;

        DescriptorPoolSizes[DescriptorPoolSizesCount].type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        DescriptorPoolSizes[DescriptorPoolSizesCount].descriptorCount = RhiState->Limits.SampledTextureViewsCount;
        ++DescriptorPoolSizesCount;

        DescriptorPoolSizes[DescriptorPoolSizesCount].type = VK_DESCRIPTOR_TYPE_SAMPLER;
        DescriptorPoolSizes[DescriptorPoolSizesCount].descriptorCount = RhiState->Limits.SamplersCount;
        ++DescriptorPoolSizesCount;

        VkDescriptorPoolCreateInfo DescriptorPoolCreateInfo{};
        DescriptorPoolCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        DescriptorPoolCreateInfo.flags =
            VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT | VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;

        DescriptorPoolCreateInfo.maxSets = 16;
        DescriptorPoolCreateInfo.poolSizeCount = DescriptorPoolSizesCount;
        DescriptorPoolCreateInfo.pPoolSizes = DescriptorPoolSizes;

        vkCreateDescriptorPool(RhiState->Dev, &DescriptorPoolCreateInfo, RhiState->vkAlloc, &RhiState->DescriptorPool);

        VulkanNameHandle(VK_OBJECT_TYPE_DESCRIPTOR_POOL, (uint64_t)RhiState->DescriptorPool, "Descriptor pools");
    }

    {
        VkDescriptorSetLayoutBinding* DescriptorLayoutBindings = PUSH_ALLOC(Scratch, VkDescriptorSetLayoutBinding, 3);
        uint32_t DescriptorLayoutBindingsCount = 0;

        DescriptorLayoutBindings[DescriptorLayoutBindingsCount].binding = 0;
        DescriptorLayoutBindings[DescriptorLayoutBindingsCount].descriptorType =
            VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;

        DescriptorLayoutBindings[DescriptorLayoutBindingsCount].descriptorCount = 1;
        DescriptorLayoutBindings[DescriptorLayoutBindingsCount].stageFlags =
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

        ++DescriptorLayoutBindingsCount;

        DescriptorLayoutBindings[DescriptorLayoutBindingsCount].binding = 1;
        DescriptorLayoutBindings[DescriptorLayoutBindingsCount].descriptorType =
            VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;

        DescriptorLayoutBindings[DescriptorLayoutBindingsCount].descriptorCount = 1;
        DescriptorLayoutBindings[DescriptorLayoutBindingsCount].stageFlags =
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

        ++DescriptorLayoutBindingsCount;

        DescriptorLayoutBindings[DescriptorLayoutBindingsCount].binding = 2;
        DescriptorLayoutBindings[DescriptorLayoutBindingsCount].descriptorType =
            VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;

        DescriptorLayoutBindings[DescriptorLayoutBindingsCount].descriptorCount = 1;
        DescriptorLayoutBindings[DescriptorLayoutBindingsCount].stageFlags =
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

        ++DescriptorLayoutBindingsCount;

        VkDescriptorSetLayoutCreateInfo DescriptorSetLayoutCreateInfo{};
        DescriptorSetLayoutCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        DescriptorSetLayoutCreateInfo.bindingCount = DescriptorLayoutBindingsCount;
        DescriptorSetLayoutCreateInfo.pBindings = DescriptorLayoutBindings;

        VK_CHECK(vkCreateDescriptorSetLayout(RhiState->Dev, &DescriptorSetLayoutCreateInfo, RhiState->vkAlloc,
                                             &RhiState->ConstantsDescriptorTable.Layout));

        VulkanNameHandle(VK_OBJECT_TYPE_DESCRIPTOR_SET_LAYOUT, (uint64_t)RhiState->ConstantsDescriptorTable.Layout,
                         "Constants Descriptor Set Layout");

        VkDescriptorSetAllocateInfo DescriptorSetAllocInfo{};
        DescriptorSetAllocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        DescriptorSetAllocInfo.descriptorPool = RhiState->DescriptorPool;
        DescriptorSetAllocInfo.descriptorSetCount = 1;
        DescriptorSetAllocInfo.pSetLayouts = &RhiState->ConstantsDescriptorTable.Layout;

        VK_CHECK(vkAllocateDescriptorSets(RhiState->Dev, &DescriptorSetAllocInfo, &RhiState->ConstantsDescriptorTable.Set));

        VulkanNameHandle(VK_OBJECT_TYPE_DESCRIPTOR_SET, (uint64_t)RhiState->ConstantsDescriptorTable.Set,
                         "Constants Descriptor Set");

        uint64_t BufferSize = 0;
        BufferSize += CbvOffset(RhiState->Limits.FrameConstantSize);
        BufferSize += RhiState->Limits.MaxPassCount * CbvOffset(RhiState->Limits.PassConstantSize);
        BufferSize += RhiState->Limits.MaxDrawCount * CbvOffset(RhiState->Limits.DrawConstantSize);

        DLOG("Constants Buffer Size: %" PRIu64 "kb", CEIL_DIV(BufferSize, 1 << 10));

        RhiState->ConstantsUniformBuffer =
            RhiCreateBuffer("Draw Constants", BufferSize, BufferUsage_Uniform, MemoryUsage_CpuToGpu);

        VkBuffer VulkanBuffer = (RhiState->ConstantsUniformBuffer)->Buffer;

        VkDescriptorBufferInfo* BufferInfos = PUSH_ALLOC(Scratch, VkDescriptorBufferInfo, 3);
        uint32_t BufferInfosCount = 0;

        BufferInfos[BufferInfosCount].buffer = VulkanBuffer;
        BufferInfos[BufferInfosCount].range = CbvOffset(RhiState->Limits.FrameConstantSize);
        ++BufferInfosCount;

        BufferInfos[BufferInfosCount].buffer = VulkanBuffer;
        BufferInfos[BufferInfosCount].range = CbvOffset(RhiState->Limits.PassConstantSize);
        ++BufferInfosCount;

        BufferInfos[BufferInfosCount].buffer = VulkanBuffer;
        BufferInfos[BufferInfosCount].range = CbvOffset(RhiState->Limits.DrawConstantSize);
        ++BufferInfosCount;

        VkWriteDescriptorSet* DescriptorWrites = PUSH_ALLOC(Scratch, VkWriteDescriptorSet, BufferInfosCount);

        for (uint32_t i = 0; i < BufferInfosCount; ++i) {
            VkDescriptorBufferInfo* BufferInfo = &BufferInfos[i];

            DescriptorWrites[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            DescriptorWrites[i].dstSet = RhiState->ConstantsDescriptorTable.Set;
            DescriptorWrites[i].dstBinding = i;
            DescriptorWrites[i].descriptorCount = 1;
            DescriptorWrites[i].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            DescriptorWrites[i].pBufferInfo = BufferInfo;
        }

        vkUpdateDescriptorSets(RhiState->Dev, BufferInfosCount, DescriptorWrites, 0, nullptr);
    }

    {
        VkDescriptorBindingFlags BindingFlags =
            VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;

        VkDescriptorSetLayoutBindingFlagsCreateInfo BindingFlagsCreateInfo{};
        BindingFlagsCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
        BindingFlagsCreateInfo.bindingCount = 1;
        BindingFlagsCreateInfo.pBindingFlags = &BindingFlags;

        VkDescriptorSetLayoutBinding DescriptorLayoutBinding{};
        DescriptorLayoutBinding.binding = 0;
        DescriptorLayoutBinding.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        DescriptorLayoutBinding.descriptorCount = RhiState->Limits.SampledTextureViewsCount;
        DescriptorLayoutBinding.stageFlags =
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;

        VkDescriptorSetLayoutCreateInfo DescriptorSetLayoutCreateInfo{};
        DescriptorSetLayoutCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        DescriptorSetLayoutCreateInfo.pNext = &BindingFlagsCreateInfo;
        DescriptorSetLayoutCreateInfo.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
        DescriptorSetLayoutCreateInfo.bindingCount = 1;
        DescriptorSetLayoutCreateInfo.pBindings = &DescriptorLayoutBinding;

        VK_CHECK(vkCreateDescriptorSetLayout(RhiState->Dev, &DescriptorSetLayoutCreateInfo, RhiState->vkAlloc,
                                             &RhiState->TexturesDescriptorTable.Layout));

        VulkanNameHandle(VK_OBJECT_TYPE_DESCRIPTOR_SET_LAYOUT, (uint64_t)RhiState->TexturesDescriptorTable.Layout,
                         "Textures Descriptor Set Layout");

        VkDescriptorSetAllocateInfo DescriptorSetAllocInfo{};
        DescriptorSetAllocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        DescriptorSetAllocInfo.descriptorPool = RhiState->DescriptorPool;
        DescriptorSetAllocInfo.descriptorSetCount = 1;
        DescriptorSetAllocInfo.pSetLayouts = &RhiState->TexturesDescriptorTable.Layout;

        VK_CHECK(vkAllocateDescriptorSets(RhiState->Dev, &DescriptorSetAllocInfo, &RhiState->TexturesDescriptorTable.Set));

        VulkanNameHandle(VK_OBJECT_TYPE_DESCRIPTOR_SET, (uint64_t)RhiState->TexturesDescriptorTable.Set,
                         "Textures Descriptor Set");
    }

    {
        VkDescriptorBindingFlags BindingFlags =
            VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;

        VkDescriptorSetLayoutBindingFlagsCreateInfo BindingFlagsCreateInfo{};
        BindingFlagsCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
        BindingFlagsCreateInfo.bindingCount = 1;
        BindingFlagsCreateInfo.pBindingFlags = &BindingFlags;

        VkDescriptorSetLayoutBinding DescriptorLayoutBinding{};
        DescriptorLayoutBinding.binding = 0;
        DescriptorLayoutBinding.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        DescriptorLayoutBinding.descriptorCount = RhiState->Limits.SamplersCount;
        DescriptorLayoutBinding.stageFlags =
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;

        VkDescriptorSetLayoutCreateInfo DescriptorSetLayoutCreateInfo{};
        DescriptorSetLayoutCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        DescriptorSetLayoutCreateInfo.pNext = &BindingFlagsCreateInfo;
        DescriptorSetLayoutCreateInfo.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
        DescriptorSetLayoutCreateInfo.bindingCount = 1;
        DescriptorSetLayoutCreateInfo.pBindings = &DescriptorLayoutBinding;

        VK_CHECK(vkCreateDescriptorSetLayout(RhiState->Dev, &DescriptorSetLayoutCreateInfo, RhiState->vkAlloc,
                                             &RhiState->SamplersDescriptorTable.Layout));

        VulkanNameHandle(VK_OBJECT_TYPE_DESCRIPTOR_SET_LAYOUT, (uint64_t)RhiState->SamplersDescriptorTable.Layout,
                         "Samplers Descriptor Set Layout");

        VkDescriptorSetAllocateInfo DescriptorSetAllocInfo{};
        DescriptorSetAllocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        DescriptorSetAllocInfo.descriptorPool = RhiState->DescriptorPool;
        DescriptorSetAllocInfo.descriptorSetCount = 1;
        DescriptorSetAllocInfo.pSetLayouts = &RhiState->SamplersDescriptorTable.Layout;

        VK_CHECK(vkAllocateDescriptorSets(RhiState->Dev, &DescriptorSetAllocInfo, &RhiState->SamplersDescriptorTable.Set));

        VulkanNameHandle(VK_OBJECT_TYPE_DESCRIPTOR_SET, (uint64_t)RhiState->SamplersDescriptorTable.Set,
                         "Samplers Descriptor Set");
    }

    VulkanCreateComputeLayouts();
    Scratch->At = ScratchMark;
}

