static rhi_capabilities
RhiGetCapabilities()
{
    return RhiState->Capabilities;
}

static uint32_t
RhiGetStorageBufferOffsetAlignment()
{
    return 4;
}

static void
D3D12CreateComputeRootSignature()
{
    D3D12_ROOT_PARAMETER Parameters[8];
    memset(Parameters, 0, sizeof(Parameters));
    Parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;

    for (uint32_t i = 0; i < RHI_MAX_COMPUTE_BUFFERS; ++i) {
        Parameters[1 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
        Parameters[1 + i].Descriptor.ShaderRegister = i;
        Parameters[1 + i].Descriptor.RegisterSpace = 3;
    }

    Parameters[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    Parameters[5].Descriptor.RegisterSpace = 4;

    D3D12_DESCRIPTOR_RANGE Textures{};
    Textures.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    Textures.NumDescriptors = RhiState->Limits.SampledTextureViewsCount;
    Textures.RegisterSpace = 1;
    Parameters[6].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    Parameters[6].DescriptorTable.NumDescriptorRanges = 1;
    Parameters[6].DescriptorTable.pDescriptorRanges = &Textures;

    D3D12_DESCRIPTOR_RANGE Samplers{};
    Samplers.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
    Samplers.NumDescriptors = RhiState->Limits.SamplersCount;
    Samplers.RegisterSpace = 2;
    Parameters[7].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    Parameters[7].DescriptorTable.NumDescriptorRanges = 1;
    Parameters[7].DescriptorTable.pDescriptorRanges = &Samplers;

    D3D12_ROOT_SIGNATURE_DESC Desc{};
    Desc.NumParameters = COUNT(Parameters);
    Desc.pParameters = Parameters;

    ID3DBlob* Signature = nullptr;
    ID3DBlob* Error = nullptr;
    HRESULT Result = D3D12SerializeRootSignature(&Desc, D3D_ROOT_SIGNATURE_VERSION_1, &Signature, &Error);

    if (Error)
        Error->Release();

    D3D12_CHECK(Result);
    D3D12_CHECK(RhiState->Dev->CreateRootSignature(0, Signature->GetBufferPointer(), Signature->GetBufferSize(),
                                                   IID_ID3D12RootSignature, (void**)&RhiState->ComputeRootSignature));

    Signature->Release();
}

static rhi_compute_pipeline
RhiCreateComputePipeline(alloc* Scratch, const char* Name, rhi_compute_pipeline_desc* Desc)
{
    DASSERT(Scratch);

    RhiValidateComputePipeline(Desc);
    DASSERT((RhiState->Capabilities.Flags & Capability_Compute) &&
            (!Desc->RayQuery || (RhiState->Capabilities.Flags & Capability_RayQuery)));
    DASSERT(Desc->Shader->Stage == Shader_Compute);

    rhi_compute_pipeline Pipeline = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.ComputePipelinesCount; ++i) {
        if (!RhiState->ComputePipelines[i].Pso) {
            Pipeline = &RhiState->ComputePipelines[i];
            break;
        }
    }

    DASSERT(Pipeline, "D3D12 compute pipeline pool exhausted");

    D3D12_COMPUTE_PIPELINE_STATE_DESC Native{};
    Native.pRootSignature = RhiState->ComputeRootSignature;
    Native.CS = Desc->Shader->Bytecode;
    D3D12_CHECK(RhiState->Dev->CreateComputePipelineState(&Native, IID_ID3D12PipelineState, (void**)&Pipeline->Pso));

    Pipeline->ThreadsX = Desc->ThreadsX;
    Pipeline->ThreadsY = Desc->ThreadsY;
    Pipeline->ThreadsZ = Desc->ThreadsZ;
    Pipeline->BufferMask = Desc->BufferMask;
    Pipeline->RayQuery = Desc->RayQuery;

    D3D12NameObject(Pipeline->Pso, Name);

    return Pipeline;
}

static void
RhiDestroyComputePipeline(rhi_compute_pipeline Pipeline)
{
    Pipeline->Pso->Release();
    *Pipeline = rhi_compute_pipeline_data{};
}

static void
RhiCmdBindComputePipeline(rhi_cmdlist Cmd, rhi_compute_pipeline Pipeline)
{
    DASSERT(Cmd && !Cmd->InPass && Pipeline && Pipeline->Pso);

    Cmd->BoundComputePipeline = Pipeline;
}

static void
RhiCmdBindComputeBuffer(rhi_cmdlist Cmd, uint32_t Slot, rhi_buffer Buffer, uint64_t Offset)
{
    DASSERT(Cmd && !Cmd->InPass && Slot < RHI_MAX_COMPUTE_BUFFERS);

    uint32_t Alignment = RhiGetStorageBufferOffsetAlignment();
    DASSERT(Buffer && (Buffer->Usage & BufferUsage_Storage) && Offset < Buffer->Size && !(Offset % Alignment));

    Cmd->ComputeBuffers[Slot] = Buffer;
    Cmd->ComputeOffsets[Slot] = Offset;
}

static void
RhiCmdBindComputeAccelerationStructure(rhi_cmdlist Cmd, rhi_acceleration_structure Structure)
{
    DASSERT(Cmd && !Cmd->InPass && Structure && Structure->InstanceCapacity && Structure->Built);

    Cmd->ComputeAccelerationStructure = Structure;
}

static void
RhiSetComputeConstant(rhi_cmdlist Cmd, byteview Data)
{
    DASSERT(Cmd && !Cmd->InPass && Data.Size <= RhiState->Limits.DrawConstantSize);

    uint32_t ConstantsEnd = Cmd->DrawConstantHead + CbvOffset(RhiState->Limits.DrawConstantSize);
    uint64_t ConstantsSize = RhiGetBufferSize(RhiState->ConstantsBuffer);
    DASSERT(ConstantsEnd <= ConstantsSize);

    memcpy(RhiMapBuffer(RhiState->ConstantsBuffer) + Cmd->DrawConstantHead, Data.Data, Data.Size);
}

static void
RhiCmdDispatch(rhi_cmdlist Cmd, uint32_t X, uint32_t Y, uint32_t Z)
{
    DASSERT(Cmd && !Cmd->InPass && Cmd->BoundComputePipeline && X && Y && Z);
    DASSERT(X <= 65535 && Y <= 65535 && Z <= 65535);

    uint32_t ConstantsEnd = Cmd->DrawConstantHead + CbvOffset(RhiState->Limits.DrawConstantSize);
    uint64_t ConstantsSize = RhiGetBufferSize(RhiState->ConstantsBuffer);
    DASSERT(ConstantsEnd <= ConstantsSize);

    rhi_compute_pipeline Pipeline = Cmd->BoundComputePipeline;
    Cmd->List->SetPipelineState(Pipeline->Pso);
    Cmd->List->SetComputeRootSignature(RhiState->ComputeRootSignature);
    Cmd->List->SetComputeRootConstantBufferView(0, RhiState->ConstantsBuffer->GpuAddress + Cmd->DrawConstantHead);

    for (uint32_t i = 0; i < RHI_MAX_COMPUTE_BUFFERS; ++i) {
        if (!(Pipeline->BufferMask & (1u << i)))
            continue;

        rhi_buffer Buffer = Cmd->ComputeBuffers[i];
        DASSERT(Buffer);

        RhiCmdTransitionBuffer(Cmd, Buffer, BufferState_ShaderWrite);
        RhiCmdUavBarrierBuffer(Cmd, Buffer);
        Cmd->List->SetComputeRootUnorderedAccessView(1 + i, Buffer->GpuAddress + Cmd->ComputeOffsets[i]);
    }

    if (Pipeline->RayQuery) {
        DASSERT(Cmd->ComputeAccelerationStructure && Cmd->ComputeAccelerationStructure->Built);

        Cmd->List->SetComputeRootShaderResourceView(5, Cmd->ComputeAccelerationStructure->Storage->GpuAddress);
    }

    Cmd->List->SetComputeRootDescriptorTable(6, SrvGpuHandle(0));
    Cmd->List->SetComputeRootDescriptorTable(7, SamplerGpuHandle(0));
    Cmd->List->Dispatch(X, Y, Z);
    Cmd->DrawConstantHead += CbvOffset(RhiState->Limits.DrawConstantSize);

    if (Cmd->BoundGraphicsPipeline)
        RhiCmdBindGraphicsPipeline(Cmd, Cmd->BoundGraphicsPipeline);
}
