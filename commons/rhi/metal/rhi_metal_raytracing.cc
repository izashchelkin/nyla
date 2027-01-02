static rhi_acceleration_structure
MetalCreateAccelerationStructure(const char* Name, MTLAccelerationStructureDescriptor* Desc)
{
    DASSERT(RhiState->Capabilities.Flags & Capability_RayQuery);

    rhi_acceleration_structure Structure = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.AccelerationStructuresCount; ++i) {
        if (!RhiState->AccelerationStructures[i].Structure) {
            Structure = &RhiState->AccelerationStructures[i];
            break;
        }
    }

    DASSERT(Structure, "Metal acceleration structure pool exhausted");

    MTLAccelerationStructureSizes Sizes = [RhiState->Dev accelerationStructureSizesWithDescriptor:Desc];
    Structure->Structure = [RhiState->Dev newAccelerationStructureWithSize:Sizes.accelerationStructureSize];
    MetalCheck(Structure->Structure, nil);
    Structure->Scratch = RhiCreateBuffer(Name, MAX(Sizes.buildScratchBufferSize, (NSUInteger)1),
                                         BufferUsage_AccelerationStructureScratch, MemoryUsage_GpuOnly);

#if RHI_NAMES
    Structure->Structure.label = MetalString(Name);
#endif
    return Structure;
}

static MTLPrimitiveAccelerationStructureDescriptor*
MetalBottomLevelDescriptor(rhi_raytracing_geometry* Geometry, uint32_t Count)
{
    DASSERT(Geometry && Count && Count <= RHI_MAX_RAYTRACING_GEOMETRIES);

    NSMutableArray* Geometries = [NSMutableArray arrayWithCapacity:Count];

    for (uint32_t i = 0; i < Count; ++i) {
        rhi_raytracing_geometry* Source = &Geometry[i];
        DASSERT(Source->Vertices);

        uint32_t PrimitiveCount = RhiRaytracingPrimitiveCount(
            Source, RhiGetBufferSize(Source->Vertices), Source->Indices ? RhiGetBufferSize(Source->Indices) : 0);
        DASSERT(Source->Vertices->Usage & BufferUsage_AccelerationStructureInput);

        MTLAccelerationStructureTriangleGeometryDescriptor* Native =
            [MTLAccelerationStructureTriangleGeometryDescriptor descriptor];

        Native.vertexBuffer = Source->Vertices->Buffer;
        Native.vertexBufferOffset = Source->VertexOffset;
        Native.vertexStride = Source->VertexStride;
        Native.vertexFormat = MTLAttributeFormatFloat3;
        Native.triangleCount = PrimitiveCount;
        Native.opaque = Source->Opaque;

        if (Source->Indices) {
            DASSERT(Source->Indices->Usage & BufferUsage_AccelerationStructureInput);

            Native.indexBuffer = Source->Indices->Buffer;
            Native.indexBufferOffset = Source->IndexOffset;
            Native.indexType = MTLIndexTypeUInt32;
        }

        [Geometries addObject:Native];
    }

    MTLPrimitiveAccelerationStructureDescriptor* Desc = [MTLPrimitiveAccelerationStructureDescriptor descriptor];
    Desc.geometryDescriptors = Geometries;

    return Desc;
}

static rhi_acceleration_structure
RhiCreateBottomLevelAccelerationStructure(const char* Name, rhi_raytracing_geometry* Geometry, uint32_t Count)
{
    rhi_acceleration_structure Structure =
        MetalCreateAccelerationStructure(Name, MetalBottomLevelDescriptor(Geometry, Count));
    Structure->GeometryCount = Count;

    return Structure;
}

static rhi_acceleration_structure
RhiCreateTopLevelAccelerationStructure(const char* Name, uint32_t InstanceCapacity)
{
    DASSERT(InstanceCapacity && InstanceCapacity <= (1u << 20));

    MTLInstanceAccelerationStructureDescriptor* Desc = [MTLInstanceAccelerationStructureDescriptor descriptor];
    Desc.instanceCount = InstanceCapacity;
    Desc.instanceDescriptorType = MTLAccelerationStructureInstanceDescriptorTypeUserID;
    Desc.instanceDescriptorStride = sizeof(MTLAccelerationStructureUserIDInstanceDescriptor);

    rhi_acceleration_structure Structure = MetalCreateAccelerationStructure(Name, Desc);
    Structure->InstanceCapacity = InstanceCapacity;

    return Structure;
}

static void
RhiDestroyAccelerationStructure(rhi_acceleration_structure Structure)
{
    [Structure->Structure release];
    RhiDestroyBuffer(Structure->Scratch);
    *Structure = rhi_acceleration_structure_data{};
}

static void
MetalBuildAccelerationStructure(rhi_cmdlist Cmd, rhi_acceleration_structure Structure,
                                MTLAccelerationStructureDescriptor* Desc)
{
    DASSERT(Cmd && Cmd->CommandBuffer && !Cmd->Pass);

    MetalEndRender(Cmd);
    MetalEndBlit(Cmd);
    id<MTLAccelerationStructureCommandEncoder> Encoder = [Cmd->CommandBuffer accelerationStructureCommandEncoder];
    MetalCheck(Encoder, nil);

    if (Cmd->Flags & MetalFlag_FencePending)
        [Encoder waitForFence:Cmd->Fence];

    for (uint32_t i = 0; i < Structure->ChildCount; ++i)
        [Encoder useResource:Structure->Children[i]->Structure usage:MTLResourceUsageRead];

    [Encoder buildAccelerationStructure:Structure->Structure
                             descriptor:Desc
                          scratchBuffer:Structure->Scratch->Buffer
                    scratchBufferOffset:0];

    [Encoder updateFence:Cmd->Fence];
    [Encoder endEncoding];
    Cmd->Flags |= MetalFlag_FencePending;
    Structure->Built = true;
}

static void
RhiCmdBuildBottomLevelAccelerationStructure(rhi_cmdlist Cmd, rhi_acceleration_structure Structure,
                                            rhi_raytracing_geometry* Geometry, uint32_t Count)
{
    DASSERT(Cmd && Cmd->CommandBuffer && !Cmd->Pass && Structure && Structure->GeometryCount);
    DASSERT(Count == Structure->GeometryCount);

    MetalBuildAccelerationStructure(Cmd, Structure, MetalBottomLevelDescriptor(Geometry, Count));
}

static void
RhiCmdBuildTopLevelAccelerationStructure(rhi_cmdlist Cmd, rhi_acceleration_structure Structure,
                                         rhi_raytracing_instance* Instances, uint32_t Count)
{
    DASSERT(Cmd && Cmd->CommandBuffer && !Cmd->Pass && Structure && Structure->InstanceCapacity &&
            Count <= Structure->InstanceCapacity);

    DASSERT(Instances && Count);

    rhi_buffer Upload = RhiCreateBuffer("RaytracingInstances",
                                        (uint64_t)Count * sizeof(MTLAccelerationStructureUserIDInstanceDescriptor),
                                        BufferUsage_AccelerationStructureInput, MemoryUsage_CpuToGpu);

    Upload->NextBuild = Cmd->BuildBuffers;
    Cmd->BuildBuffers = Upload;

    MTLAccelerationStructureUserIDInstanceDescriptor* Native =
        (MTLAccelerationStructureUserIDInstanceDescriptor*)RhiMapBuffer(Upload);

    NSMutableArray* Children = [NSMutableArray arrayWithCapacity:Count];
    Structure->ChildCount = 0;

    for (uint32_t i = 0; i < Count; ++i) {
        RhiValidateRaytracingInstance(&Instances[i]);
        DASSERT(Instances[i].BottomLevel->GeometryCount && Instances[i].BottomLevel->Built);

        Native[i] = MTLAccelerationStructureUserIDInstanceDescriptor{};

        for (uint32_t Col = 0; Col < 4; ++Col)
            Native[i].transformationMatrix.columns[Col] = MTLPackedFloat3{
                Instances[i].Transform[0][Col], Instances[i].Transform[1][Col], Instances[i].Transform[2][Col]};

        Native[i].mask = Instances[i].Mask;
        Native[i].userID = Instances[i].Id;

        if (Instances[i].Flags & RaytracingInstance_DisableTriangleCull)
            Native[i].options |= MTLAccelerationStructureInstanceOptionDisableTriangleCulling;

        if (Instances[i].Flags & RaytracingInstance_FrontCounterclockwise)
            Native[i].options |= MTLAccelerationStructureInstanceOptionTriangleFrontFacingWindingCounterClockwise;

        if (Instances[i].Flags & RaytracingInstance_ForceOpaque)
            Native[i].options |= MTLAccelerationStructureInstanceOptionOpaque;

        if (Instances[i].Flags & RaytracingInstance_ForceNonOpaque)
            Native[i].options |= MTLAccelerationStructureInstanceOptionNonOpaque;

        uint32_t Child = 0;

        while (Child < Structure->ChildCount && Structure->Children[Child] != Instances[i].BottomLevel)
            ++Child;

        if (Child == Structure->ChildCount) {
            DASSERT(Child < RHI_MAX_ACCELERATION_STRUCTURES);

            Structure->Children[Child] = Instances[i].BottomLevel;
            [Children addObject:Instances[i].BottomLevel->Structure];
            ++Structure->ChildCount;
        }

        Native[i].accelerationStructureIndex = Child;
    }

    MTLInstanceAccelerationStructureDescriptor* Desc = [MTLInstanceAccelerationStructureDescriptor descriptor];
    Desc.instanceDescriptorType = MTLAccelerationStructureInstanceDescriptorTypeUserID;
    Desc.instanceDescriptorStride = sizeof(MTLAccelerationStructureUserIDInstanceDescriptor);
    Desc.instanceDescriptorBuffer = Upload->Buffer;
    Desc.instanceCount = Count;
    Desc.instancedAccelerationStructures = Children;
    MetalBuildAccelerationStructure(Cmd, Structure, Desc);
}
