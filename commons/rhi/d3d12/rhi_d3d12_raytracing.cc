static void
D3D12RaytracingGeometry(rhi_raytracing_geometry* Geometry, D3D12_RAYTRACING_GEOMETRY_DESC* Native)
{
    DASSERT(Geometry && Geometry->Vertices);
    RhiRaytracingPrimitiveCount(Geometry, RhiGetBufferSize(Geometry->Vertices),
                               Geometry->Indices ? RhiGetBufferSize(Geometry->Indices) : 0);
    DASSERT(Geometry->Vertices->Usage & BufferUsage_AccelerationStructureInput);

    *Native = D3D12_RAYTRACING_GEOMETRY_DESC{};
    Native->Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
    Native->Flags = Geometry->Opaque ? D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE : D3D12_RAYTRACING_GEOMETRY_FLAG_NONE;
    Native->Triangles.VertexBuffer.StartAddress = Geometry->Vertices->GpuAddress + Geometry->VertexOffset;
    Native->Triangles.VertexBuffer.StrideInBytes = Geometry->VertexStride;
    Native->Triangles.VertexCount = Geometry->VertexCount;
    Native->Triangles.VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT;

    if (Geometry->Indices) {
        DASSERT(Geometry->Indices->Usage & BufferUsage_AccelerationStructureInput);

        Native->Triangles.IndexBuffer = Geometry->Indices->GpuAddress + Geometry->IndexOffset;
        Native->Triangles.IndexCount = Geometry->IndexCount;
        Native->Triangles.IndexFormat = DXGI_FORMAT_R32_UINT;
    }
}

static rhi_acceleration_structure
D3D12CreateAccelerationStructure(const char* Name, D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS* Inputs)
{
    DASSERT(RhiState->Capabilities.Flags & Capability_RayQuery);

    rhi_acceleration_structure Structure = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.AccelerationStructuresCount; ++i) {
        if (!RhiState->AccelerationStructures[i].Storage) {
            Structure = &RhiState->AccelerationStructures[i];
            break;
        }
    }

    DASSERT(Structure, "D3D12 acceleration structure pool exhausted");

    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO Sizes{};
    RhiState->RaytracingDevice->GetRaytracingAccelerationStructurePrebuildInfo(Inputs, &Sizes);
    DASSERT(Sizes.ResultDataMaxSizeInBytes && Sizes.ScratchDataSizeInBytes);

    Structure->Storage = RhiCreateBuffer(
        Name, ALIGN_UP(Sizes.ResultDataMaxSizeInBytes, D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT),
        BufferUsage_AccelerationStructure, MemoryUsage_GpuOnly);

    Structure->Scratch = RhiCreateBuffer(
        Name, ALIGN_UP(Sizes.ScratchDataSizeInBytes, D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT),
        BufferUsage_AccelerationStructureScratch, MemoryUsage_GpuOnly);

    return Structure;
}

static rhi_acceleration_structure
RhiCreateBottomLevelAccelerationStructure(const char* Name, rhi_raytracing_geometry* Geometry, uint32_t Count)
{
    DASSERT(Geometry && Count && Count <= RHI_MAX_RAYTRACING_GEOMETRIES);

    D3D12_RAYTRACING_GEOMETRY_DESC Native[RHI_MAX_RAYTRACING_GEOMETRIES];

    for (uint32_t i = 0; i < Count; ++i)
        D3D12RaytracingGeometry(&Geometry[i], &Native[i]);

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS Inputs{};
    Inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
    Inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    Inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
    Inputs.NumDescs = Count;
    Inputs.pGeometryDescs = Native;

    rhi_acceleration_structure Structure = D3D12CreateAccelerationStructure(Name, &Inputs);
    Structure->GeometryCount = Count;

    return Structure;
}

static rhi_acceleration_structure
RhiCreateTopLevelAccelerationStructure(const char* Name, uint32_t InstanceCapacity)
{
    DASSERT(InstanceCapacity && InstanceCapacity <= (1u << 20));

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS Inputs{};
    Inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
    Inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    Inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
    Inputs.NumDescs = InstanceCapacity;

    rhi_acceleration_structure Structure = D3D12CreateAccelerationStructure(Name, &Inputs);
    Structure->InstanceCapacity = InstanceCapacity;

    return Structure;
}

static void
RhiDestroyAccelerationStructure(rhi_acceleration_structure Structure)
{
    RhiDestroyBuffer(Structure->Storage);
    RhiDestroyBuffer(Structure->Scratch);
    *Structure = rhi_acceleration_structure_data{};
}

static void
D3D12BuildAccelerationStructure(rhi_cmdlist Cmd, rhi_acceleration_structure Structure,
                                D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS* Inputs)
{
    DASSERT(Cmd && !Cmd->InPass && Cmd->RaytracingList);

    RhiCmdTransitionBuffer(Cmd, Structure->Scratch, BufferState_AccelerationStructureScratch);
    RhiCmdUavBarrierBuffer(Cmd, Structure->Scratch);
    RhiCmdUavBarrierBuffer(Cmd, Structure->Storage);

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC Build{};
    Build.Inputs = *Inputs;
    Build.DestAccelerationStructureData = Structure->Storage->GpuAddress;
    Build.ScratchAccelerationStructureData = Structure->Scratch->GpuAddress;
    Cmd->RaytracingList->BuildRaytracingAccelerationStructure(&Build, 0, nullptr);
    RhiCmdUavBarrierBuffer(Cmd, Structure->Storage);
    Structure->Built = true;
}

static void
RhiCmdBuildBottomLevelAccelerationStructure(rhi_cmdlist Cmd, rhi_acceleration_structure Structure,
                                            rhi_raytracing_geometry* Geometry, uint32_t Count)
{
    DASSERT(Cmd && !Cmd->InPass && Cmd->RaytracingList && Structure && Structure->GeometryCount);
    DASSERT(Geometry && Count == Structure->GeometryCount);

    D3D12_RAYTRACING_GEOMETRY_DESC Native[RHI_MAX_RAYTRACING_GEOMETRIES];

    for (uint32_t i = 0; i < Count; ++i) {
        D3D12RaytracingGeometry(&Geometry[i], &Native[i]);
        RhiCmdTransitionBuffer(Cmd, Geometry[i].Vertices, BufferState_AccelerationStructureInput);

        if (Geometry[i].Indices)
            RhiCmdTransitionBuffer(Cmd, Geometry[i].Indices, BufferState_AccelerationStructureInput);
    }

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS Inputs{};
    Inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
    Inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    Inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
    Inputs.NumDescs = Count;
    Inputs.pGeometryDescs = Native;
    D3D12BuildAccelerationStructure(Cmd, Structure, &Inputs);
}

static void
RhiCmdBuildTopLevelAccelerationStructure(rhi_cmdlist Cmd, rhi_acceleration_structure Structure,
                                         rhi_raytracing_instance* Instances, uint32_t Count)
{
    DASSERT(Cmd && !Cmd->InPass && Cmd->RaytracingList && Structure && Structure->InstanceCapacity &&
            Count <= Structure->InstanceCapacity);

    DASSERT(Instances && Count);

    rhi_buffer Upload = RhiCreateBuffer("RaytracingInstances", (uint64_t)Count * sizeof(D3D12_RAYTRACING_INSTANCE_DESC),
                                        BufferUsage_AccelerationStructureInput, MemoryUsage_CpuToGpu);

    Upload->NextBuild = Cmd->BuildBuffers;
    Cmd->BuildBuffers = Upload;

    D3D12_RAYTRACING_INSTANCE_DESC* Native = (D3D12_RAYTRACING_INSTANCE_DESC*)RhiMapBuffer(Upload);

    for (uint32_t i = 0; i < Count; ++i) {
        RhiValidateRaytracingInstance(&Instances[i]);
        DASSERT(Instances[i].BottomLevel->GeometryCount && Instances[i].BottomLevel->Built);

        Native[i] = D3D12_RAYTRACING_INSTANCE_DESC{};
        memcpy(Native[i].Transform, Instances[i].Transform, sizeof(Native[i].Transform));
        Native[i].InstanceID = Instances[i].Id;
        Native[i].InstanceMask = Instances[i].Mask;
        Native[i].Flags = Instances[i].Flags;
        Native[i].AccelerationStructure = Instances[i].BottomLevel->Storage->GpuAddress;
    }

    RhiUnmapBuffer(Upload);

    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS Inputs{};
    Inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
    Inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    Inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
    Inputs.NumDescs = Count;
    Inputs.InstanceDescs = Upload->GpuAddress;
    D3D12BuildAccelerationStructure(Cmd, Structure, &Inputs);
}
