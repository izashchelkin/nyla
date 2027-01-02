static void
VulkanDetectRayQuery(alloc* Scratch, const char** Extensions, uint32_t* ExtensionCount)
{
    uint8_t* Mark = Scratch->At;
    uint32_t Count = 0;
    VK_CHECK(vkEnumerateDeviceExtensionProperties(RhiState->PhysDev, nullptr, &Count, nullptr));

    VkExtensionProperties* Properties = PUSH_ALLOC(Scratch, VkExtensionProperties, Count);
    VK_CHECK(vkEnumerateDeviceExtensionProperties(RhiState->PhysDev, nullptr, &Count, Properties));

    const char* Required[] = {VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME, VK_KHR_RAY_QUERY_EXTENSION_NAME,
                              VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME};

    bool Available = (RhiState->Capabilities.Flags & Capability_Compute);

    for (uint32_t i = 0; i < COUNT(Required); ++i) {
        bool Found = false;

        for (uint32_t j = 0; j < Count; ++j)
            Found |= !strcmp(Required[i], Properties[j].extensionName);

        Available &= Found;
    }

    if (Available) {
        VkPhysicalDeviceRayQueryFeaturesKHR RayQuery{};
        RayQuery.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;

        VkPhysicalDeviceAccelerationStructureFeaturesKHR Acceleration{};
        Acceleration.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
        Acceleration.pNext = &RayQuery;

        VkPhysicalDeviceVulkan12Features V12{};
        V12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
        V12.pNext = &Acceleration;

        VkPhysicalDeviceFeatures2 Features{};
        Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        Features.pNext = &V12;
        RhiState->Procs.vkGetPhysicalDeviceFeatures2(RhiState->PhysDev, &Features);
        RhiState->Capabilities.Flags &= ~Capability_RayQuery;

        if (V12.bufferDeviceAddress && Acceleration.accelerationStructure && RayQuery.rayQuery)
            RhiState->Capabilities.Flags |= Capability_RayQuery;

        if (RhiState->Capabilities.Flags & Capability_RayQuery) {
            for (uint32_t i = 0; i < COUNT(Required); ++i) {
                bool Enabled = false;

                for (uint32_t j = 0; j < *ExtensionCount; ++j)
                    Enabled |= !strcmp(Extensions[j], Required[i]);

                if (!Enabled)
                    Extensions[(*ExtensionCount)++] = Required[i];
            }

            VkPhysicalDeviceAccelerationStructurePropertiesKHR AccelerationProperties{};
            AccelerationProperties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR;

            VkPhysicalDeviceProperties2 PhysicalProperties{};
            PhysicalProperties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
            PhysicalProperties.pNext = &AccelerationProperties;
            RhiState->Procs.vkGetPhysicalDeviceProperties2(RhiState->PhysDev, &PhysicalProperties);
            RhiState->AccelerationStructureScratchAlignment =
                AccelerationProperties.minAccelerationStructureScratchOffsetAlignment;
        }
    }

    Scratch->At = Mark;
}

static uint32_t
VulkanRaytracingGeometry(rhi_raytracing_geometry* Geometry, VkAccelerationStructureGeometryKHR* Native)
{
    DASSERT(Geometry && Geometry->Vertices);
    DASSERT(Geometry->Vertices->Usage & BufferUsage_AccelerationStructureInput);

    uint32_t PrimitiveCount = RhiRaytracingPrimitiveCount(Geometry, RhiGetBufferSize(Geometry->Vertices),
                                                          Geometry->Indices ? RhiGetBufferSize(Geometry->Indices) : 0);

    *Native = VkAccelerationStructureGeometryKHR{};
    Native->sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    Native->geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
    Native->flags = Geometry->Opaque ? VK_GEOMETRY_OPAQUE_BIT_KHR : 0;

    VkAccelerationStructureGeometryTrianglesDataKHR* Triangles = &Native->geometry.triangles;
    Triangles->sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    Triangles->vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
    Triangles->vertexData.deviceAddress = Geometry->Vertices->Address + Geometry->VertexOffset;
    Triangles->vertexStride = Geometry->VertexStride;
    Triangles->maxVertex = Geometry->VertexCount - 1;
    Triangles->indexType = VK_INDEX_TYPE_NONE_KHR;

    if (Geometry->Indices) {
        DASSERT(Geometry->Indices->Usage & BufferUsage_AccelerationStructureInput);

        Triangles->indexType = VK_INDEX_TYPE_UINT32;
        Triangles->indexData.deviceAddress = Geometry->Indices->Address + Geometry->IndexOffset;
    }

    return PrimitiveCount;
}

static rhi_acceleration_structure
VulkanCreateAccelerationStructure(const char* Name, VkAccelerationStructureBuildGeometryInfoKHR* Build,
                                  const uint32_t* Counts)
{
    DASSERT(RhiState->Capabilities.Flags & Capability_RayQuery);

    rhi_acceleration_structure Structure = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.AccelerationStructuresCount; ++i) {
        if (!RhiState->AccelerationStructures[i].Structure) {
            Structure = &RhiState->AccelerationStructures[i];
            break;
        }
    }

    DASSERT(Structure, "Vulkan acceleration structure pool exhausted");

    VkAccelerationStructureBuildSizesInfoKHR Sizes{};
    Sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    RhiState->Procs.vkGetAccelerationStructureBuildSizesKHR(RhiState->Dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                                                            Build, Counts, &Sizes);

    Structure->Storage =
        RhiCreateBuffer(Name, Sizes.accelerationStructureSize, BufferUsage_AccelerationStructure, MemoryUsage_GpuOnly);

    Structure->Scratch =
        RhiCreateBuffer(Name, MAX(Sizes.buildScratchSize, (VkDeviceSize)1) + RhiState->AccelerationStructureScratchAlignment,
                        BufferUsage_AccelerationStructureScratch, MemoryUsage_GpuOnly);

    Structure->ScratchOffset =
        ALIGN_UP(Structure->Scratch->Address, RhiState->AccelerationStructureScratchAlignment) - Structure->Scratch->Address;

    VkAccelerationStructureCreateInfoKHR Create{};
    Create.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
    Create.buffer = Structure->Storage->Buffer;
    Create.size = Sizes.accelerationStructureSize;
    Create.type = Build->type;
    VK_CHECK(RhiState->Procs.vkCreateAccelerationStructureKHR(RhiState->Dev, &Create, RhiState->vkAlloc, &Structure->Structure));

    VkAccelerationStructureDeviceAddressInfoKHR Address{};
    Address.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
    Address.accelerationStructure = Structure->Structure;
    Structure->Address = RhiState->Procs.vkGetAccelerationStructureDeviceAddressKHR(RhiState->Dev, &Address);
    VulkanNameHandle(VK_OBJECT_TYPE_ACCELERATION_STRUCTURE_KHR, (uint64_t)Structure->Structure, Name);

    return Structure;
}

static rhi_acceleration_structure
RhiCreateBottomLevelAccelerationStructure(const char* Name, rhi_raytracing_geometry* Geometry, uint32_t Count)
{
    DASSERT(Geometry && Count && Count <= RHI_MAX_RAYTRACING_GEOMETRIES);

    VkAccelerationStructureGeometryKHR Native[RHI_MAX_RAYTRACING_GEOMETRIES];
    uint32_t Counts[RHI_MAX_RAYTRACING_GEOMETRIES];

    for (uint32_t i = 0; i < Count; ++i)
        Counts[i] = VulkanRaytracingGeometry(&Geometry[i], &Native[i]);

    VkAccelerationStructureBuildGeometryInfoKHR Build{};
    Build.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    Build.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    Build.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    Build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    Build.geometryCount = Count;
    Build.pGeometries = Native;

    rhi_acceleration_structure Structure = VulkanCreateAccelerationStructure(Name, &Build, Counts);
    Structure->GeometryCount = Count;

    return Structure;
}

static rhi_acceleration_structure
RhiCreateTopLevelAccelerationStructure(const char* Name, uint32_t InstanceCapacity)
{
    DASSERT(InstanceCapacity && InstanceCapacity <= (1u << 20));

    VkAccelerationStructureGeometryKHR Geometry{};
    Geometry.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    Geometry.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    Geometry.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;

    VkAccelerationStructureBuildGeometryInfoKHR Build{};
    Build.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    Build.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    Build.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    Build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    Build.geometryCount = 1;
    Build.pGeometries = &Geometry;

    rhi_acceleration_structure Structure = VulkanCreateAccelerationStructure(Name, &Build, &InstanceCapacity);
    Structure->InstanceCapacity = InstanceCapacity;

    return Structure;
}

static void
RhiDestroyAccelerationStructure(rhi_acceleration_structure Structure)
{
    RhiState->Procs.vkDestroyAccelerationStructureKHR(RhiState->Dev, Structure->Structure, RhiState->vkAlloc);
    RhiDestroyBuffer(Structure->Storage);
    RhiDestroyBuffer(Structure->Scratch);
    *Structure = rhi_acceleration_structure_data{};
}

static void
VulkanBuildAccelerationStructure(rhi_cmdlist Cmd, rhi_acceleration_structure Structure,
                                 VkAccelerationStructureBuildGeometryInfoKHR* Build,
                                 const VkAccelerationStructureBuildRangeInfoKHR* Ranges)
{
    DASSERT(Cmd && !Cmd->InPass);

    VkMemoryBarrier2 Barrier{};
    Barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    Barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    Barrier.srcAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    Barrier.dstStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
    Barrier.dstAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR |
                            VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR | VK_ACCESS_2_SHADER_READ_BIT;

    VkDependencyInfo Dependency{};
    Dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    Dependency.memoryBarrierCount = 1;
    Dependency.pMemoryBarriers = &Barrier;
    vkCmdPipelineBarrier2(Cmd->Cmdbuf, &Dependency);
    Build->dstAccelerationStructure = Structure->Structure;
    Build->scratchData.deviceAddress = Structure->Scratch->Address + Structure->ScratchOffset;
    RhiState->Procs.vkCmdBuildAccelerationStructuresKHR(Cmd->Cmdbuf, 1, Build, &Ranges);
    Barrier.srcStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
    Barrier.srcAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    Barrier.dstStageMask =
        VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;

    Barrier.dstAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR;
    vkCmdPipelineBarrier2(Cmd->Cmdbuf, &Dependency);
    Structure->Built = true;
}

static void
RhiCmdBuildBottomLevelAccelerationStructure(rhi_cmdlist Cmd, rhi_acceleration_structure Structure,
                                            rhi_raytracing_geometry* Geometry, uint32_t Count)
{
    DASSERT(Cmd && !Cmd->InPass && Structure && Structure->GeometryCount);
    DASSERT(Geometry && Count == Structure->GeometryCount);

    VkAccelerationStructureGeometryKHR Native[RHI_MAX_RAYTRACING_GEOMETRIES];
    VkAccelerationStructureBuildRangeInfoKHR Ranges[RHI_MAX_RAYTRACING_GEOMETRIES];

    for (uint32_t i = 0; i < Count; ++i) {
        Ranges[i] = VkAccelerationStructureBuildRangeInfoKHR{};
        Ranges[i].primitiveCount = VulkanRaytracingGeometry(&Geometry[i], &Native[i]);
        RhiCmdTransitionBuffer(Cmd, Geometry[i].Vertices, BufferState_AccelerationStructureInput);

        if (Geometry[i].Indices)
            RhiCmdTransitionBuffer(Cmd, Geometry[i].Indices, BufferState_AccelerationStructureInput);
    }

    VkAccelerationStructureBuildGeometryInfoKHR Build{};
    Build.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    Build.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    Build.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    Build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    Build.geometryCount = Count;
    Build.pGeometries = Native;
    VulkanBuildAccelerationStructure(Cmd, Structure, &Build, Ranges);
}

static void
RhiCmdBuildTopLevelAccelerationStructure(rhi_cmdlist Cmd, rhi_acceleration_structure Structure,
                                         rhi_raytracing_instance* Instances, uint32_t Count)
{
    DASSERT(Cmd && !Cmd->InPass && Structure && Structure->InstanceCapacity && Count <= Structure->InstanceCapacity);
    DASSERT(Instances && Count);

    rhi_buffer Upload =
        RhiCreateBuffer("RaytracingInstances", (uint64_t)Count * sizeof(VkAccelerationStructureInstanceKHR),
                        BufferUsage_AccelerationStructureInput, MemoryUsage_CpuToGpu);

    Upload->NextTextureCopy = Cmd->TextureCopyBuffers;
    Cmd->TextureCopyBuffers = Upload;

    VkAccelerationStructureInstanceKHR* Native = (VkAccelerationStructureInstanceKHR*)RhiMapBuffer(Upload);

    for (uint32_t i = 0; i < Count; ++i) {
        RhiValidateRaytracingInstance(&Instances[i]);
        DASSERT(Instances[i].BottomLevel->GeometryCount && Instances[i].BottomLevel->Built);

        Native[i] = VkAccelerationStructureInstanceKHR{};
        memcpy(Native[i].transform.matrix, Instances[i].Transform, sizeof(Native[i].transform.matrix));
        Native[i].instanceCustomIndex = Instances[i].Id;
        Native[i].mask = Instances[i].Mask;
        Native[i].flags = Instances[i].Flags;
        Native[i].accelerationStructureReference = Instances[i].BottomLevel->Address;
    }

    RhiUnmapBuffer(Upload);

    VkAccelerationStructureGeometryKHR Geometry{};
    Geometry.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    Geometry.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    Geometry.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    Geometry.geometry.instances.data.deviceAddress = Upload->Address;

    VkAccelerationStructureBuildGeometryInfoKHR Build{};
    Build.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    Build.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    Build.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    Build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    Build.geometryCount = 1;
    Build.pGeometries = &Geometry;

    VkAccelerationStructureBuildRangeInfoKHR Range{};
    Range.primitiveCount = Count;
    VulkanBuildAccelerationStructure(Cmd, Structure, &Build, &Range);
}
