static uint32_t
RhiGetTextureCopyRowPitch(rhi_texture_format Format, uint32_t Width)
{
    return TextureCopyRowBytes(Format, Width);
}

static bool
RhiSupportsTextureFormat(rhi_texture_format Format)
{
    VkFormatProperties Properties{};
    RhiState->Procs.vkGetPhysicalDeviceFormatProperties(RhiState->PhysDev, ConvertTextureFormatIntoVkFormat(Format, nullptr),
                                                        &Properties);

    VkFormatFeatureFlags Required = VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;

    return (Properties.optimalTilingFeatures & Required) == Required;
}

static VkImageCreateInfo
VulkanTextureCreateInfo(uint32_t Width, uint32_t Height, uint32_t MipLevels, rhi_texture_usage Usage,
                        rhi_texture_format Format)
{
    VkImageCreateInfo Info{};
    Info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    Info.imageType = VK_IMAGE_TYPE_2D;
    Info.format = ConvertTextureFormatIntoVkFormat(Format, nullptr);
    Info.extent = VkExtent3D{Width, Height, 1};
    Info.mipLevels = MipLevels ? MipLevels : 1;
    Info.arrayLayers = 1;
    Info.samples = VK_SAMPLE_COUNT_1_BIT;
    Info.tiling = VK_IMAGE_TILING_OPTIMAL;
    Info.usage = ConvertTextureUsageToVkImageUsageFlags(Usage);
    Info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    Info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    return Info;
}

static VkMemoryRequirements
VulkanTextureMemoryRequirements(uint32_t Width, uint32_t Height, uint32_t MipLevels, rhi_texture_usage Usage,
                                rhi_texture_format Format)
{
    VkImageCreateInfo Info = VulkanTextureCreateInfo(Width, Height, MipLevels, Usage, Format);

    VkDeviceImageMemoryRequirements Query{};
    Query.sType = VK_STRUCTURE_TYPE_DEVICE_IMAGE_MEMORY_REQUIREMENTS;
    Query.pCreateInfo = &Info;

    VkMemoryRequirements2 Requirements{};
    Requirements.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2;
    vkGetDeviceImageMemoryRequirements(RhiState->Dev, &Query, &Requirements);

    return Requirements.memoryRequirements;
}

static rhi_texture_data*
VulkanCreateTextureImage(const char* Name, uint32_t Width, uint32_t Height, uint32_t MipLevels,
                         rhi_memory_usage MemoryUsage, rhi_texture_usage TextureUsage, rhi_texture_format TextureFormat,
                         VkImageCreateInfo* Info)
{
    ValidateTextureDescription(Width, Height, MipLevels, MemoryUsage, TextureFormat);

#ifndef NDEBUG
    bool Supported = RhiSupportsTextureFormat(TextureFormat);
    DASSERT(Supported, "device does not support texture format");
#endif

    rhi_texture_data* Texture = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.TexturesCount; ++i) {
        if (!(RhiState->Textures[i].Flags & VulkanFlag_Used)) {
            Texture = &RhiState->Textures[i];
            break;
        }
    }

    DASSERT(Texture, "vulkan texture pool exhausted");

    memset(Texture, 0, sizeof(*Texture));
    Texture->Flags = VulkanFlag_Used;
    Texture->MipLevels = MipLevels ? MipLevels : 1;
    Texture->Usage = TextureUsage;
    Texture->Extent = VkExtent3D{Width, Height, 1};
    Texture->Format = ConvertTextureFormatIntoVkFormat(TextureFormat, &Texture->AspectMask);

    VK_CHECK(vkCreateImage(RhiState->Dev, Info, RhiState->vkAlloc, &Texture->Image));
    VulkanNameHandle(VK_OBJECT_TYPE_IMAGE, (uint64_t)Texture->Image, Name);

    return Texture;
}

static rhi_texture
RhiCreateTexture(const char* Name, uint32_t Width, uint32_t Height, uint32_t MipLevels, rhi_memory_usage MemoryUsage,
                 rhi_texture_usage TextureUsage, rhi_texture_format TextureFormat)
{
    VkImageCreateInfo Info = VulkanTextureCreateInfo(Width, Height, MipLevels, TextureUsage, TextureFormat);
    rhi_texture_data* Texture =
        VulkanCreateTextureImage(Name, Width, Height, MipLevels, MemoryUsage, TextureUsage, TextureFormat, &Info);

    Texture->MemorySize = ChargeTextureMemory(TextureFormat, Width, Height, Texture->MipLevels);

    VkMemoryRequirements Requirements;
    vkGetImageMemoryRequirements(RhiState->Dev, Texture->Image, &Requirements);

    VkMemoryAllocateInfo AllocInfo{};
    AllocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    AllocInfo.allocationSize = Requirements.size;
    AllocInfo.memoryTypeIndex =
        VulkanFindMemoryTypeIndex(Requirements, ConvertMemoryUsageIntoVkMemoryPropertyFlags(MemoryUsage));

    VK_CHECK(vkAllocateMemory(RhiState->Dev, &AllocInfo, RhiState->vkAlloc, &Texture->Memory));
    VK_CHECK(vkBindImageMemory(RhiState->Dev, Texture->Image, Texture->Memory, 0));

    return Texture;
}

#define VULKAN_MAX_FORMAT_MODIFIERS 64

static bool
RhiGetDrmDevice(uint32_t* Major, uint32_t* Minor)
{
    *Major = RhiState->DrmMajor;
    *Minor = RhiState->DrmMinor;

    return RhiState->DrmDevice;
}

static VkFormatFeatureFlags
VulkanTextureUsageFormatFeatures(rhi_texture_usage Usage)
{
    VkFormatFeatureFlags Features = 0;

    if (Usage & TextureUsage_ShaderSampled)
        Features |= VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;

    if (Usage & TextureUsage_ColorTarget)
        Features |= VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT;

    if (Usage & TextureUsage_TransferSrc)
        Features |= VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;

    if (Usage & TextureUsage_TransferDst)
        Features |= VK_FORMAT_FEATURE_TRANSFER_DST_BIT;

    return Features;
}

static bool
VulkanModifierShareable(VkFormat Format, rhi_texture_usage Usage, uint64_t Modifier, VkExternalMemoryFeatureFlags Feature)
{
    VkPhysicalDeviceImageDrmFormatModifierInfoEXT ModifierInfo{};
    ModifierInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_DRM_FORMAT_MODIFIER_INFO_EXT;
    ModifierInfo.drmFormatModifier = Modifier;
    ModifierInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkPhysicalDeviceExternalImageFormatInfo External{};
    External.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO;
    External.pNext = &ModifierInfo;
    External.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;

    VkPhysicalDeviceImageFormatInfo2 Info{};
    Info.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2;
    Info.pNext = &External;
    Info.format = Format;
    Info.type = VK_IMAGE_TYPE_2D;
    Info.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
    Info.usage = ConvertTextureUsageToVkImageUsageFlags(Usage);

    VkExternalImageFormatProperties ExternalProperties{};
    ExternalProperties.sType = VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES;

    VkImageFormatProperties2 Properties{};
    Properties.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2;
    Properties.pNext = &ExternalProperties;

    VkResult Result = RhiState->Procs.vkGetPhysicalDeviceImageFormatProperties2(RhiState->PhysDev, &Info, &Properties);
    if (Result != VK_SUCCESS)
        return false;

    return ExternalProperties.externalMemoryProperties.externalMemoryFeatures & Feature;
}

static uint32_t
VulkanFilterModifiers(VkFormat Format, rhi_texture_usage Usage, uint64_t* Candidates, uint32_t CandidatesCount,
                      VkExternalMemoryFeatureFlags Feature, uint64_t* Modifiers, uint32_t Capacity)
{
    VkDrmFormatModifierPropertiesEXT Supported[VULKAN_MAX_FORMAT_MODIFIERS];

    VkDrmFormatModifierPropertiesListEXT List{};
    List.sType = VK_STRUCTURE_TYPE_DRM_FORMAT_MODIFIER_PROPERTIES_LIST_EXT;
    List.drmFormatModifierCount = VULKAN_MAX_FORMAT_MODIFIERS;
    List.pDrmFormatModifierProperties = Supported;

    VkFormatProperties2 Properties{};
    Properties.sType = VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2;
    Properties.pNext = &List;
    RhiState->Procs.vkGetPhysicalDeviceFormatProperties2(RhiState->PhysDev, Format, &Properties);

    VkFormatFeatureFlags Required = VulkanTextureUsageFormatFeatures(Usage);
    uint32_t Count = 0;

    for (uint32_t j = 0; j < List.drmFormatModifierCount && Count < Capacity; ++j) {
        VkDrmFormatModifierPropertiesEXT* Modifier = &Supported[j];
        if (Modifier->drmFormatModifierPlaneCount != 1)
            continue;

        if ((Modifier->drmFormatModifierTilingFeatures & Required) != Required)
            continue;

        bool Candidate = !Candidates;
        for (uint32_t i = 0; i < CandidatesCount && !Candidate; ++i)
            Candidate = Candidates[i] == Modifier->drmFormatModifier;

        if (Candidate && VulkanModifierShareable(Format, Usage, Modifier->drmFormatModifier, Feature))
            Modifiers[Count++] = Modifier->drmFormatModifier;
    }

    return Count;
}

static rhi_texture
RhiCreateExportedTexture(const char* Name, uint32_t Width, uint32_t Height, rhi_texture_usage TextureUsage,
                         rhi_texture_format TextureFormat, uint64_t* Candidates, uint32_t CandidatesCount,
                         rhi_shared_texture* Export)
{
    DASSERT(RhiState->Capabilities.Flags & Capability_ExportTexture, "device cannot export textures");
    DASSERT(!(TextureUsage & TextureUsage_Present), "presentable textures cannot be exported");

    VkFormat Format = ConvertTextureFormatIntoVkFormat(TextureFormat, nullptr);
    uint64_t Modifiers[VULKAN_MAX_FORMAT_MODIFIERS];
    uint32_t ModifiersCount = VulkanFilterModifiers(Format, TextureUsage, Candidates, CandidatesCount,
                                                    VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT, Modifiers,
                                                    VULKAN_MAX_FORMAT_MODIFIERS);
    if (!ModifiersCount)
        return nullptr;

    VkImageDrmFormatModifierListCreateInfoEXT ModifierList{};
    ModifierList.sType = VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_LIST_CREATE_INFO_EXT;
    ModifierList.drmFormatModifierCount = ModifiersCount;
    ModifierList.pDrmFormatModifiers = Modifiers;

    VkExternalMemoryImageCreateInfo External{};
    External.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    External.pNext = &ModifierList;
    External.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;

    VkImageCreateInfo Info = VulkanTextureCreateInfo(Width, Height, 1, TextureUsage, TextureFormat);
    Info.pNext = &External;
    Info.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;

    rhi_texture_data* Texture = VulkanCreateTextureImage(Name, Width, Height, 1, MemoryUsage_GpuOnly, TextureUsage,
                                                         TextureFormat, &Info);
    Texture->MemorySize = ChargeTextureMemory(TextureFormat, Width, Height, 1);

    VkMemoryRequirements Requirements;
    vkGetImageMemoryRequirements(RhiState->Dev, Texture->Image, &Requirements);

    VkMemoryDedicatedAllocateInfo Dedicated{};
    Dedicated.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
    Dedicated.image = Texture->Image;

    VkExportMemoryAllocateInfo ExportInfo{};
    ExportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
    ExportInfo.pNext = &Dedicated;
    ExportInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;

    VkMemoryAllocateInfo AllocInfo{};
    AllocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    AllocInfo.pNext = &ExportInfo;
    AllocInfo.allocationSize = Requirements.size;
    AllocInfo.memoryTypeIndex = VulkanFindMemoryTypeIndex(Requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    VK_CHECK(vkAllocateMemory(RhiState->Dev, &AllocInfo, RhiState->vkAlloc, &Texture->Memory));
    VK_CHECK(vkBindImageMemory(RhiState->Dev, Texture->Image, Texture->Memory, 0));

    VkMemoryGetFdInfoKHR FdInfo{};
    FdInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR;
    FdInfo.memory = Texture->Memory;
    FdInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
    VK_CHECK(RhiState->Procs.vkGetMemoryFdKHR(RhiState->Dev, &FdInfo, &Export->Fd));

    VkImageDrmFormatModifierPropertiesEXT Chosen{};
    Chosen.sType = VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_PROPERTIES_EXT;
    VK_CHECK(RhiState->Procs.vkGetImageDrmFormatModifierPropertiesEXT(RhiState->Dev, Texture->Image, &Chosen));

    VkImageSubresource Plane{VK_IMAGE_ASPECT_MEMORY_PLANE_0_BIT_EXT, 0, 0};
    VkSubresourceLayout Layout{};
    RhiState->Procs.vkGetImageSubresourceLayout(RhiState->Dev, Texture->Image, &Plane, &Layout);

    Export->Modifier = Chosen.drmFormatModifier;
    Export->Offset = (uint32_t)Layout.offset;
    Export->Pitch = (uint32_t)Layout.rowPitch;

    return Texture;
}

static uint32_t
RhiGetImportModifiers(rhi_texture_format TextureFormat, rhi_texture_usage TextureUsage, uint64_t* Modifiers,
                      uint32_t Capacity)
{
    if (!(RhiState->Capabilities.Flags & Capability_ExportTexture))
        return 0;

    VkFormat Format = ConvertTextureFormatIntoVkFormat(TextureFormat, nullptr);

    return VulkanFilterModifiers(Format, TextureUsage, nullptr, 0, VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT,
                                 Modifiers, Capacity);
}

static rhi_texture
RhiImportTexture(const char* Name, uint32_t Width, uint32_t Height, rhi_texture_usage TextureUsage,
                 rhi_texture_format TextureFormat, rhi_shared_texture* Import)
{
    DASSERT(RhiState->Capabilities.Flags & Capability_ExportTexture, "device cannot import textures");
    DASSERT(!(TextureUsage & TextureUsage_Present), "presentable textures cannot be imported");

    VkFormat Format = ConvertTextureFormatIntoVkFormat(TextureFormat, nullptr);
    if (!VulkanModifierShareable(Format, TextureUsage, Import->Modifier, VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT))
        return nullptr;

    VkMemoryFdPropertiesKHR FdProperties{};
    FdProperties.sType = VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR;
    if (RhiState->Procs.vkGetMemoryFdPropertiesKHR(RhiState->Dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, Import->Fd,
                                                   &FdProperties) != VK_SUCCESS)
        return nullptr;

    VkSubresourceLayout Plane{};
    Plane.offset = Import->Offset;
    Plane.rowPitch = Import->Pitch;

    VkImageDrmFormatModifierExplicitCreateInfoEXT Explicit{};
    Explicit.sType = VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_EXPLICIT_CREATE_INFO_EXT;
    Explicit.drmFormatModifier = Import->Modifier;
    Explicit.drmFormatModifierPlaneCount = 1;
    Explicit.pPlaneLayouts = &Plane;

    VkExternalMemoryImageCreateInfo External{};
    External.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    External.pNext = &Explicit;
    External.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;

    VkImageCreateInfo Info = VulkanTextureCreateInfo(Width, Height, 1, TextureUsage, TextureFormat);
    Info.pNext = &External;
    Info.tiling = VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;

    VkImage Image = VK_NULL_HANDLE;
    if (vkCreateImage(RhiState->Dev, &Info, RhiState->vkAlloc, &Image) != VK_SUCCESS)
        return nullptr;

    VkMemoryRequirements Requirements;
    vkGetImageMemoryRequirements(RhiState->Dev, Image, &Requirements);
    Requirements.memoryTypeBits &= FdProperties.memoryTypeBits;

    int Fd = Requirements.memoryTypeBits ? fcntl(Import->Fd, F_DUPFD_CLOEXEC, 0) : -1;
    if (Fd < 0) {
        vkDestroyImage(RhiState->Dev, Image, RhiState->vkAlloc);
        return nullptr;
    }

    VkMemoryDedicatedAllocateInfo Dedicated{};
    Dedicated.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
    Dedicated.image = Image;

    VkImportMemoryFdInfoKHR ImportInfo{};
    ImportInfo.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR;
    ImportInfo.pNext = &Dedicated;
    ImportInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
    ImportInfo.fd = Fd;

    VkMemoryAllocateInfo AllocInfo{};
    AllocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    AllocInfo.pNext = &ImportInfo;
    AllocInfo.allocationSize = Requirements.size;
    AllocInfo.memoryTypeIndex = BitScanForward32(Requirements.memoryTypeBits);

    VkDeviceMemory Memory = VK_NULL_HANDLE;
    if (vkAllocateMemory(RhiState->Dev, &AllocInfo, RhiState->vkAlloc, &Memory) != VK_SUCCESS) {
        close(Fd);
        vkDestroyImage(RhiState->Dev, Image, RhiState->vkAlloc);
        return nullptr;
    }

    if (vkBindImageMemory(RhiState->Dev, Image, Memory, 0) != VK_SUCCESS) {
        vkFreeMemory(RhiState->Dev, Memory, RhiState->vkAlloc);
        vkDestroyImage(RhiState->Dev, Image, RhiState->vkAlloc);
        return nullptr;
    }

    rhi_texture_data* Texture = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.TexturesCount && !Texture; ++i) {
        if (!(RhiState->Textures[i].Flags & VulkanFlag_Used))
            Texture = &RhiState->Textures[i];
    }

    DASSERT(Texture, "vulkan texture pool exhausted");

    memset(Texture, 0, sizeof(*Texture));
    Texture->Flags = VulkanFlag_Used;
    Texture->MipLevels = 1;
    Texture->Usage = TextureUsage;
    Texture->Extent = VkExtent3D{Width, Height, 1};
    Texture->Format = ConvertTextureFormatIntoVkFormat(TextureFormat, &Texture->AspectMask);
    Texture->Image = Image;
    Texture->Memory = Memory;
    Texture->State = TextureState_External;
    Texture->Layout = VK_IMAGE_LAYOUT_GENERAL;
    VulkanNameHandle(VK_OBJECT_TYPE_IMAGE, (uint64_t)Image, Name);

    return Texture;
}

static rhi_allocation_info
RhiGetTextureAllocationInfo(uint32_t Width, uint32_t Height, uint32_t MipLevels, rhi_texture_usage Usage,
                            rhi_texture_format Format)
{
    ValidateTextureDescription(Width, Height, MipLevels, MemoryUsage_GpuOnly, Format);

    VkMemoryRequirements Requirements = VulkanTextureMemoryRequirements(Width, Height, MipLevels, Usage, Format);

    return rhi_allocation_info{Requirements.size, Requirements.alignment};
}

static rhi_heap
RhiCreateHeap(const char* Name, rhi_heap_kind Kind, uint64_t Size)
{
    ValidateHeapDescription(Kind, Size);

    rhi_heap_data* Heap = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.HeapsCount; ++i) {
        if (!(RhiState->Heaps[i].Flags & VulkanFlag_Used)) {
            Heap = &RhiState->Heaps[i];
            break;
        }
    }

    DASSERT(Heap, "vulkan heap pool exhausted");

    rhi_texture_usage Usage =
        (rhi_texture_usage)(TextureUsage_ShaderSampled | TextureUsage_TransferSrc | TextureUsage_TransferDst);

    VkMemoryRequirements Requirements{};

    if (Kind == HeapKind_RenderTargets) {
        Requirements = VulkanTextureMemoryRequirements(
            64, 64, 1, (rhi_texture_usage)(Usage | TextureUsage_ColorTarget), R8G8B8A8_UNORM);

        Requirements.memoryTypeBits &=
            VulkanTextureMemoryRequirements(64, 64, 1, (rhi_texture_usage)(Usage | TextureUsage_DepthStencil),
                                            D32_Float)
                .memoryTypeBits;
    } else {
        Requirements = VulkanTextureMemoryRequirements(64, 64, 1, Usage, R8G8B8A8_UNORM);
    }

    *Heap = rhi_heap_data{};
    Heap->Flags = VulkanFlag_Used;
    Heap->Kind = Kind;
    Heap->Size = Size;
    Heap->MemoryType = VulkanFindMemoryTypeIndex(Requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    MemChargeGpu(Size);

    VkMemoryAllocateInfo AllocInfo{};
    AllocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    AllocInfo.allocationSize = Size;
    AllocInfo.memoryTypeIndex = Heap->MemoryType;

    VK_CHECK(vkAllocateMemory(RhiState->Dev, &AllocInfo, RhiState->vkAlloc, &Heap->Memory));
    VulkanNameHandle(VK_OBJECT_TYPE_DEVICE_MEMORY, (uint64_t)Heap->Memory, Name);

    return Heap;
}

static rhi_texture
RhiCreatePlacedTexture(const char* Name, rhi_heap Heap, uint64_t Offset, uint32_t Width, uint32_t Height,
                       uint32_t MipLevels, rhi_texture_usage TextureUsage, rhi_texture_format TextureFormat)
{
    DASSERT(Heap && (Heap->Flags & VulkanFlag_Used), "invalid heap");

    VkImageCreateInfo Info = VulkanTextureCreateInfo(Width, Height, MipLevels, TextureUsage, TextureFormat);
    rhi_texture_data* Texture = VulkanCreateTextureImage(Name, Width, Height, MipLevels, MemoryUsage_GpuOnly,
                                                         TextureUsage, TextureFormat, &Info);

    VkMemoryRequirements Requirements;
    vkGetImageMemoryRequirements(RhiState->Dev, Texture->Image, &Requirements);
    ValidateTexturePlacement(Heap->Kind, Heap->Size, Offset, TextureUsage,
                             rhi_allocation_info{Requirements.size, Requirements.alignment});

    ASSERT_ALWAYS(Requirements.memoryTypeBits & (1u << Heap->MemoryType),
                  "Vulkan texture cannot use its heap's memory type");

#ifndef NDEBUG
    for (uint32_t i = 0; i < RhiState->Limits.TexturesCount; ++i) {
        rhi_texture_data* Other = RhiState->Textures + i;
        bool Overlaps = Other->Heap == Heap &&
                        PlacementsOverlap(Offset, Requirements.size, Other->HeapOffset, Other->HeapSize);
        DASSERT(!Overlaps, "placed texture overlaps a live placed texture");
    }
#endif

    Texture->Heap = Heap;
    Texture->HeapOffset = Offset;
    Texture->HeapSize = Requirements.size;
    ++Heap->Placed;

    VK_CHECK(vkBindImageMemory(RhiState->Dev, Texture->Image, Heap->Memory, Offset));

    return Texture;
}

static void
RhiDestroyHeap(rhi_heap Heap)
{
    DASSERT(Heap && (Heap->Flags & VulkanFlag_Used) && !Heap->Placed, "destroy placed textures before their heap");

    vkFreeMemory(RhiState->Dev, Heap->Memory, RhiState->vkAlloc);
    MemUnchargeGpu(Heap->Size);
    *Heap = rhi_heap_data{};
}

static rhi_texture_view_data*
VulkanCreateTextureView(rhi_texture_view_data* TextureViews, uint32_t TextureViewsCount, const char* Name,
                        rhi_texture Texture, rhi_texture_format Format, uint32_t AspectMask, uint32_t MipLevels)
{
    rhi_texture_view_data* View = nullptr;

    for (uint32_t i = 0; i < TextureViewsCount; ++i) {
        if (!(TextureViews[i].Flags & VulkanFlag_Used)) {
            View = &TextureViews[i];
            break;
        }
    }

    DASSERT(View, "vulkan texture view pool exhausted");

    memset(View, 0, sizeof(*View));

    View->Texture = Texture;
    View->Flags = VulkanFlag_Used;

    View->ImageViewType = VK_IMAGE_VIEW_TYPE_2D;
    View->SubresourceRange = VkImageSubresourceRange{};
    View->SubresourceRange.aspectMask = AspectMask;
    View->SubresourceRange.baseMipLevel = 0;
    View->SubresourceRange.levelCount = MipLevels;
    View->SubresourceRange.baseArrayLayer = 0;
    View->SubresourceRange.layerCount = 1;

    View->Format = Format == TextureFormatNone ? Texture->Format : ConvertTextureFormatIntoVkFormat(Format, nullptr);

    VkImageViewCreateInfo ImageViewCreateInfo{};
    ImageViewCreateInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ImageViewCreateInfo.image = Texture->Image;
    ImageViewCreateInfo.viewType = View->ImageViewType;
    ImageViewCreateInfo.format = View->Format;
    ImageViewCreateInfo.subresourceRange = View->SubresourceRange;

    VK_CHECK(vkCreateImageView(RhiState->Dev, &ImageViewCreateInfo, RhiState->vkAlloc, &View->ImageView));

    VulkanNameHandle(VK_OBJECT_TYPE_IMAGE_VIEW, (uint64_t)View->ImageView, Name);

    return View;
}

static rhi_sampled_texture_view
RhiCreateSampledTextureView(const char* Name, rhi_texture Texture, rhi_texture_format Format)
{
    if (Texture->AspectMask & VK_IMAGE_ASPECT_DEPTH_BIT) {
        return VulkanCreateTextureView(RhiState->SampledTextureViews, RhiState->Limits.SampledTextureViewsCount, Name, Texture,
                                       TextureFormatNone, VK_IMAGE_ASPECT_DEPTH_BIT, Texture->MipLevels);
    }

    return VulkanCreateTextureView(RhiState->SampledTextureViews, RhiState->Limits.SampledTextureViewsCount, Name, Texture,
                                   Format, VK_IMAGE_ASPECT_COLOR_BIT, Texture->MipLevels);
}

static rhi_render_target_view
RhiCreateRenderTargetView(const char* Name, rhi_texture Texture, rhi_texture_format Format)
{
    return VulkanCreateTextureView(RhiState->RenderTargetViews, RhiState->Limits.RenderTargetViewsCount, Name, Texture, Format,
                                   VK_IMAGE_ASPECT_COLOR_BIT, 1);
}

static rhi_depth_stencil_view
RhiCreateDepthStencilView(const char* Name, rhi_texture Texture, rhi_texture_format Format)
{
    return VulkanCreateTextureView(RhiState->DepthStencilViews, RhiState->Limits.DepthStencilViewsCount, Name, Texture, Format,
                                   Texture->AspectMask, 1);
}

static void
RhiCmdTransitionTexture(rhi_cmdlist Cmd, rhi_texture Texture, rhi_texture_state NewState)
{
    VkCommandBuffer Cmdbuf = Cmd->Cmdbuf;


    vulkan_texture_state_sync_info NewSyncInfo = VulkanTextureStateGetSyncInfo(NewState);
    DASSERT(!Cmd->InPass, "texture transitions must be outside a render pass");

    vulkan_texture_state_sync_info OldSyncInfo = VulkanTextureStateGetSyncInfo(Texture->State);

    VkImageMemoryBarrier2 ImageMemoryBarrier{};
    ImageMemoryBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    ImageMemoryBarrier.srcStageMask = OldSyncInfo.Stage;
    ImageMemoryBarrier.srcAccessMask = OldSyncInfo.Access;
    ImageMemoryBarrier.dstStageMask = NewSyncInfo.Stage;
    ImageMemoryBarrier.dstAccessMask = NewSyncInfo.Access;
    ImageMemoryBarrier.oldLayout = Texture->Layout;
    ImageMemoryBarrier.newLayout = NewSyncInfo.Layout;
    ImageMemoryBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    ImageMemoryBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    ImageMemoryBarrier.image = Texture->Image;

    if (NewState == TextureState_External) {
        ImageMemoryBarrier.srcQueueFamilyIndex = RhiState->GraphicsQueue.QueueFamilyIndex;
        ImageMemoryBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_FOREIGN_EXT;
    } else if (Texture->State == TextureState_External) {
        ImageMemoryBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_FOREIGN_EXT;
        ImageMemoryBarrier.dstQueueFamilyIndex = RhiState->GraphicsQueue.QueueFamilyIndex;
    }

    ImageMemoryBarrier.subresourceRange = VkImageSubresourceRange{};
    ImageMemoryBarrier.subresourceRange.aspectMask = Texture->AspectMask;
    ImageMemoryBarrier.subresourceRange.baseMipLevel = 0;
    ImageMemoryBarrier.subresourceRange.levelCount = Texture->MipLevels;
    ImageMemoryBarrier.subresourceRange.baseArrayLayer = 0;
    ImageMemoryBarrier.subresourceRange.layerCount = 1;

    VkDependencyInfo DependencyInfo{};
    DependencyInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    DependencyInfo.imageMemoryBarrierCount = 1;
    DependencyInfo.pImageMemoryBarriers = &ImageMemoryBarrier;

    vkCmdPipelineBarrier2(Cmdbuf, &DependencyInfo);

    Texture->State = NewState;
    Texture->Layout = NewSyncInfo.Layout;
}

static VkBufferImageCopy
VulkanTextureBufferCopy(rhi_texture Texture, uint32_t MipLevel, rhi_buffer Buffer, uint32_t Offset, uint32_t Pitch)
{
    DASSERT(Texture && Texture->Image && Buffer && Buffer->Buffer, "invalid Vulkan texture copy resources");
    DASSERT(MipLevel < Texture->MipLevels, "invalid texture copy mip");

    rhi_texture_format Format = ConvertVkFormatIntoTextureFormat(Texture->Format);
    uint32_t Width = MAX(1u, Texture->Extent.width >> MipLevel);
    uint32_t Height = MAX(1u, Texture->Extent.height >> MipLevel);

    if (!Pitch)
        Pitch = RhiGetTextureCopyRowPitch(Format, Width);

    ValidateTextureBufferCopy(Format, Width, Height, Pitch, Offset, Buffer->Size, 1, IsDepthFormat(Format) ? 4 : 1);

    VkBufferImageCopy Region{};
    Region.bufferOffset = Offset;

    uint64_t RowLength = (uint64_t)(Pitch / TextureCopyBlockBytes(Format)) * (IsBlockCompressed(Format) ? 4 : 1);
    DASSERT(RowLength <= UINT32_MAX && Pitch <= INT32_MAX, "Vulkan texture copy pitch is not representable");

    Region.bufferRowLength = (uint32_t)RowLength;
    Region.imageSubresource.aspectMask = Texture->AspectMask;
    Region.imageSubresource.mipLevel = MipLevel;
    Region.imageSubresource.layerCount = 1;
    Region.imageExtent = VkExtent3D{Width, Height, 1};

    return Region;
}

static void
RhiCmdCopyTextureRegions(rhi_cmdlist Cmd, rhi_texture Dst, rhi_buffer Src, rhi_texture_copy_region* Regions,
                         uint32_t RegionCount)
{
    if (!RegionCount)
        return;

    DASSERT(Regions && Cmd && !Cmd->InPass, "texture copies must be outside a render pass");
    DASSERT(Dst && Src && (Dst->Usage & TextureUsage_TransferDst) && (Src->Usage & BufferUsage_CopySrc),
            "texture upload requires transfer usage");

    DASSERT(Dst->Layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, "texture upload requires TransferDst state");

    rhi_texture_format Format = ConvertVkFormatIntoTextureFormat(Dst->Format);
    RhiCmdTransitionBuffer(Cmd, Src, BufferState_CopySrc);
    VulkanBufferEnsureHostWritesVisible(Cmd->Cmdbuf, Src);

    VkBufferImageCopy Copies[64]{};
    uint32_t CopyCount = 0;

    for (uint32_t Index = 0; Index < RegionCount; ++Index) {
        rhi_texture_copy_region* Copy = Regions + Index;
        ValidateTextureCopyRegion(Format, Dst->Extent.width, Dst->Extent.height, Dst->MipLevels, Copy);

        uint32_t Pitch = Copy->SrcRowPitch ? Copy->SrcRowPitch : RhiGetTextureCopyRowPitch(Format, Copy->Width);
        ValidateTextureBufferCopy(Format, Copy->Width, Copy->Height, Pitch, Copy->SrcOffset, Src->Size, 1,
                                  IsDepthFormat(Format) ? 4 : 1);

        VkBufferImageCopy* Region = Copies + CopyCount++;
        *Region = VkBufferImageCopy{};
        Region->bufferOffset = Copy->SrcOffset;

        uint64_t RowLength = (uint64_t)(Pitch / TextureCopyBlockBytes(Format)) * (IsBlockCompressed(Format) ? 4 : 1);
        DASSERT(RowLength <= UINT32_MAX && Pitch <= INT32_MAX, "Vulkan texture copy pitch is not representable");

        Region->bufferRowLength = (uint32_t)RowLength;
        Region->imageSubresource.aspectMask = Dst->AspectMask;
        Region->imageSubresource.mipLevel = Copy->MipLevel;
        Region->imageSubresource.layerCount = 1;
        Region->imageOffset = VkOffset3D{(int32_t)Copy->X, (int32_t)Copy->Y, 0};
        Region->imageExtent = VkExtent3D{Copy->Width, Copy->Height, 1};

        if (CopyCount == COUNT(Copies) || Index == RegionCount - 1) {
            vkCmdCopyBufferToImage(Cmd->Cmdbuf, Src->Buffer, Dst->Image, Dst->Layout, CopyCount, Copies);
            CopyCount = 0;
        }
    }
}

static void
RhiCmdCopyTexture(rhi_cmdlist Cmd, rhi_texture Dst, uint32_t MipLevel, rhi_buffer Src, uint32_t SrcOffset,
                  uint32_t SrcRowPitch)
{
    DASSERT(Dst && MipLevel < Dst->MipLevels);

    rhi_texture_copy_region Region{
        MipLevel,  0,          0, MAX(1u, Dst->Extent.width >> MipLevel), MAX(1u, Dst->Extent.height >> MipLevel),
        SrcOffset, SrcRowPitch};

    RhiCmdCopyTextureRegions(Cmd, Dst, Src, &Region, 1);
}

static void
RhiCmdCopyTextureToBuffer(rhi_cmdlist Cmd, rhi_texture Src, uint32_t MipLevel, rhi_buffer Dst, uint32_t DstOffset)
{
    DASSERT(Cmd && !Cmd->InPass, "texture copies must be outside a render pass");
    DASSERT(Src && Dst && (Src->Usage & TextureUsage_TransferSrc) && (Dst->Usage & BufferUsage_CopyDst),
            "texture readback requires transfer usage");

    DASSERT(Src->Layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, "texture readback requires TransferSrc state");

    VkBufferImageCopy Region = VulkanTextureBufferCopy(Src, MipLevel, Dst, DstOffset, 0);
    RhiCmdTransitionBuffer(Cmd, Dst, BufferState_CopyDst);
    vkCmdCopyImageToBuffer(Cmd->Cmdbuf, Src->Image, Src->Layout, Dst->Buffer, 1, &Region);

    VkBufferMemoryBarrier2 Barrier{};
    Barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
    Barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    Barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    Barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    Barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    Barrier.buffer = Dst->Buffer;
    Barrier.offset = DstOffset;
    Barrier.size =
        (uint64_t)RhiGetTextureCopyRowPitch(ConvertVkFormatIntoTextureFormat(Src->Format), Region.imageExtent.width) *
        TextureCopyRows(ConvertVkFormatIntoTextureFormat(Src->Format), Region.imageExtent.height);

    VkDependencyInfo Dependency{};
    Dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    Dependency.bufferMemoryBarrierCount = 1;
    Dependency.pBufferMemoryBarriers = &Barrier;
    vkCmdPipelineBarrier2(Cmd->Cmdbuf, &Dependency);
}

static void
RhiCmdCopyTextureRegion(rhi_cmdlist Cmd, rhi_texture Dst, rhi_texture Src, rhi_texture_rect_copy* Copy)
{
    DASSERT(Cmd && !Cmd->InPass && Dst && Dst->Image && Src && Src->Image && Dst != Src);
    DASSERT((Dst->Usage & TextureUsage_TransferDst) && (Src->Usage & TextureUsage_TransferSrc));
    DASSERT(Dst->Layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && Src->Layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    ValidateTextureRegionCopy(ConvertVkFormatIntoTextureFormat(Dst->Format), Dst->Extent.width, Dst->Extent.height,
                              ConvertVkFormatIntoTextureFormat(Src->Format), Src->Extent.width, Src->Extent.height,
                              Copy);

    VkImageCopy Region{};
    Region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    Region.srcSubresource.layerCount = 1;
    Region.dstSubresource = Region.srcSubresource;
    Region.srcOffset = VkOffset3D{(int32_t)Copy->SrcX, (int32_t)Copy->SrcY, 0};
    Region.dstOffset = VkOffset3D{(int32_t)Copy->DstX, (int32_t)Copy->DstY, 0};
    Region.extent = VkExtent3D{Copy->Width, Copy->Height, 1};
    vkCmdCopyImage(Cmd->Cmdbuf, Src->Image, Src->Layout, Dst->Image, Dst->Layout, 1, &Region);
}

static void
RhiCmdCopyTexture(rhi_cmdlist Cmd, rhi_texture Dst, rhi_texture Src)
{
    DASSERT(Cmd && !Cmd->InPass, "texture copies must be outside a render pass");
    DASSERT(Dst && Dst->Image && Src && Src->Image && Dst != Src, "invalid texture copy resources");
    DASSERT((Dst->Usage & TextureUsage_TransferDst) && (Src->Usage & TextureUsage_TransferSrc),
            "texture copy requires transfer usage");

    DASSERT(Dst->Layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && Src->Layout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            "texture copy requires transfer states");

    rhi_texture_format SrcFormat = ConvertVkFormatIntoTextureFormat(Src->Format);
    ValidateTextureCopy(ConvertVkFormatIntoTextureFormat(Dst->Format), Dst->Extent.width, Dst->Extent.height,
                        Dst->MipLevels, SrcFormat, Src->Extent.width, Src->Extent.height, Src->MipLevels);

    if (Src->AspectMask != Dst->AspectMask) {
        uint64_t Size = (uint64_t)RhiGetTextureCopyRowPitch(SrcFormat, Src->Extent.width) *
                        TextureCopyRows(SrcFormat, Src->Extent.height);

        rhi_buffer Buffer = RhiCreateBuffer(
            "texture copy", Size, (rhi_buffer_usage)(BufferUsage_CopySrc | BufferUsage_CopyDst), MemoryUsage_GpuOnly);

        Buffer->NextTextureCopy = Cmd->TextureCopyBuffers;
        Cmd->TextureCopyBuffers = Buffer;

        for (uint32_t Mip = 0; Mip < Src->MipLevels; ++Mip) {
            RhiCmdCopyTextureToBuffer(Cmd, Src, Mip, Buffer, 0);
            RhiCmdCopyTexture(Cmd, Dst, Mip, Buffer, 0, 0);
        }

        return;
    }

    VkImageCopy Regions[64]{};
    uint32_t Count = 0;

    for (uint32_t Mip = 0; Mip < Src->MipLevels; ++Mip) {
        for (uint32_t Aspect = VK_IMAGE_ASPECT_COLOR_BIT; Aspect <= VK_IMAGE_ASPECT_STENCIL_BIT; Aspect <<= 1) {
            if (!(Src->AspectMask & Aspect))
                continue;

            DASSERT(Count < COUNT(Regions));

            VkImageCopy* Region = &Regions[Count++];
            Region->srcSubresource.aspectMask = Aspect;
            Region->srcSubresource.mipLevel = Mip;
            Region->srcSubresource.layerCount = 1;
            Region->dstSubresource = Region->srcSubresource;
            Region->extent = VkExtent3D{MAX(1u, Src->Extent.width >> Mip), MAX(1u, Src->Extent.height >> Mip), 1};
        }
    }

    vkCmdCopyImage(Cmd->Cmdbuf, Src->Image, Src->Layout, Dst->Image, Dst->Layout, Count, Regions);
}

static void
RhiCmdCopyTextureToBuffer(rhi_cmdlist Cmd, rhi_texture Src, rhi_buffer Dst, uint32_t DstOffset)
{
    RhiCmdCopyTextureToBuffer(Cmd, Src, 0, Dst, DstOffset);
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

static rhi_texture_info
RhiGetTextureInfo(rhi_texture Texture)
{
    rhi_texture_info Ret{};
    Ret.Width = Texture->Extent.width;
    Ret.Height = Texture->Extent.height;
    Ret.Format = ConvertVkFormatIntoTextureFormat(Texture->Format);

    return Ret;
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

    vkDestroyImage(RhiState->Dev, Texture->Image, RhiState->vkAlloc);

    if (Texture->Heap) {
        --Texture->Heap->Placed;
    } else {
        vkFreeMemory(RhiState->Dev, Texture->Memory, RhiState->vkAlloc);
        MemUnchargeGpu(Texture->MemorySize);
    }

    memset(Texture, 0, sizeof(*Texture));
}

static void
RhiDestroySampledTextureView(rhi_sampled_texture_view View)
{
    vkDestroyImageView(RhiState->Dev, View->ImageView, RhiState->vkAlloc);

    memset(View, 0, sizeof(*View));
}

static void
RhiDestroyRenderTargetView(rhi_render_target_view View)
{
    vkDestroyImageView(RhiState->Dev, View->ImageView, RhiState->vkAlloc);

    memset(View, 0, sizeof(*View));
}

static void
RhiDestroyDepthStencilView(rhi_depth_stencil_view View)
{
    vkDestroyImageView(RhiState->Dev, View->ImageView, RhiState->vkAlloc);

    memset(View, 0, sizeof(*View));
}
