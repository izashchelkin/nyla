static rhi_capabilities
RhiGetCapabilities()
{
    return RhiState->Capabilities;
}

static uint32_t
RhiGetStorageBufferOffsetAlignment()
{
    return (uint32_t)MAX((VkDeviceSize)4, RhiState->PhysDevProps.limits.minStorageBufferOffsetAlignment);
}

static void
VulkanCreateComputeLayouts()
{
    VkDescriptorSetLayoutBinding Binding{};
    Binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    Binding.descriptorCount = 1;
    Binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo Info{};
    Info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    Info.bindingCount = 1;
    Info.pBindings = &Binding;
    VK_CHECK(vkCreateDescriptorSetLayout(RhiState->Dev, &Info, RhiState->vkAlloc, &RhiState->ComputeConstantsLayout));

    if (RhiState->Capabilities.Flags & Capability_RayQuery) {
        Binding.descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        VK_CHECK(vkCreateDescriptorSetLayout(RhiState->Dev, &Info, RhiState->vkAlloc, &RhiState->ComputeAccelerationStructureLayout));
    }
}

static rhi_compute_pipeline
RhiCreateComputePipeline(alloc* Scratch, const char* Name, rhi_compute_pipeline_desc* Desc)
{
    DASSERT(Scratch);

    uint8_t* ScratchMark = Scratch->At;
    RhiValidateComputePipeline(Desc);
    DASSERT((RhiState->Capabilities.Flags & Capability_Compute) &&
            (!Desc->RayQuery || (RhiState->Capabilities.Flags & Capability_RayQuery)));
    DASSERT(Desc->ThreadsX <= RhiState->PhysDevProps.limits.maxComputeWorkGroupSize[0] &&
            Desc->ThreadsY <= RhiState->PhysDevProps.limits.maxComputeWorkGroupSize[1] &&
            Desc->ThreadsZ <= RhiState->PhysDevProps.limits.maxComputeWorkGroupSize[2]);

    DASSERT((uint64_t)Desc->ThreadsX * Desc->ThreadsY * Desc->ThreadsZ <=
            RhiState->PhysDevProps.limits.maxComputeWorkGroupInvocations);

    rhi_compute_pipeline Pipeline = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.ComputePipelinesCount; ++i) {
        if (!RhiState->ComputePipelines[i].Pipeline) {
            Pipeline = &RhiState->ComputePipelines[i];
            break;
        }
    }

    DASSERT(Pipeline, "Vulkan compute pipeline pool exhausted");

    VkDescriptorSetLayoutBinding Bindings[RHI_MAX_COMPUTE_BUFFERS];
    uint32_t Count = 0;

    for (uint32_t i = 0; i < RHI_MAX_COMPUTE_BUFFERS; ++i) {
        if (!(Desc->BufferMask & (1u << i)))
            continue;

        Bindings[Count] = VkDescriptorSetLayoutBinding{};
        Bindings[Count].binding = i;
        Bindings[Count].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        Bindings[Count].descriptorCount = 1;
        Bindings[Count].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        ++Count;
    }

    VkDescriptorSetLayoutCreateInfo Buffers{};
    Buffers.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    Buffers.bindingCount = Count;
    Buffers.pBindings = Bindings;
    VK_CHECK(vkCreateDescriptorSetLayout(RhiState->Dev, &Buffers, RhiState->vkAlloc, &Pipeline->BuffersLayout));

    VkDescriptorSetLayout Layouts[] = {RhiState->ComputeConstantsLayout, RhiState->TexturesDescriptorTable.Layout,
                                       RhiState->SamplersDescriptorTable.Layout, Pipeline->BuffersLayout,
                                       RhiState->ComputeAccelerationStructureLayout};

    VkPipelineLayoutCreateInfo Layout{};
    Layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    Layout.setLayoutCount = Desc->RayQuery ? 5 : 4;
    Layout.pSetLayouts = Layouts;
    VK_CHECK(vkCreatePipelineLayout(RhiState->Dev, &Layout, RhiState->vkAlloc, &Pipeline->Layout));

    spv_shader* Parsed = PUSH_ALLOC(Scratch, spv_shader, 1);
    uint32_t* Words = PUSH_ALLOC(Scratch, uint32_t, Desc->Shader->SpvCount);
    ProcessSpvShader(Parsed, Desc->Shader->Spv, Desc->Shader->SpvCount, Words);
    DASSERT(Parsed->Stage == Shader_Compute);

    VkShaderModuleCreateInfo ModuleInfo{};
    ModuleInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    ModuleInfo.codeSize = Parsed->WordCount * sizeof(uint32_t);
    ModuleInfo.pCode = Words;

    VkShaderModule Module = VK_NULL_HANDLE;
    VK_CHECK(vkCreateShaderModule(RhiState->Dev, &ModuleInfo, RhiState->vkAlloc, &Module));

    VkComputePipelineCreateInfo Native{};
    Native.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    Native.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    Native.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    Native.stage.module = Module;
    Native.stage.pName = "main";
    Native.layout = Pipeline->Layout;
    VK_CHECK(RhiState->Procs.vkCreateComputePipelines(RhiState->Dev, VK_NULL_HANDLE, 1, &Native, RhiState->vkAlloc, &Pipeline->Pipeline));
    vkDestroyShaderModule(RhiState->Dev, Module, RhiState->vkAlloc);

    Pipeline->ThreadsX = Desc->ThreadsX;
    Pipeline->ThreadsY = Desc->ThreadsY;
    Pipeline->ThreadsZ = Desc->ThreadsZ;
    Pipeline->BufferMask = Desc->BufferMask;
    Pipeline->RayQuery = Desc->RayQuery;

    VulkanNameHandle(VK_OBJECT_TYPE_PIPELINE, (uint64_t)Pipeline->Pipeline, Name);
    Scratch->At = ScratchMark;

    return Pipeline;
}

static void
RhiDestroyComputePipeline(rhi_compute_pipeline Pipeline)
{
    vkDestroyPipeline(RhiState->Dev, Pipeline->Pipeline, RhiState->vkAlloc);
    RhiState->Procs.vkDestroyPipelineLayout(RhiState->Dev, Pipeline->Layout, RhiState->vkAlloc);
    RhiState->Procs.vkDestroyDescriptorSetLayout(RhiState->Dev, Pipeline->BuffersLayout, RhiState->vkAlloc);
    *Pipeline = rhi_compute_pipeline_data{};
}

static void
RhiCmdBindComputePipeline(rhi_cmdlist Cmd, rhi_compute_pipeline Pipeline)
{
    DASSERT(Cmd && !Cmd->InPass && Pipeline && Pipeline->Pipeline);

    Cmd->BoundComputePipeline = Pipeline;
}

static void
RhiCmdBindComputeBuffer(rhi_cmdlist Cmd, uint32_t Slot, rhi_buffer Buffer, uint64_t Offset)
{
    DASSERT(Cmd && !Cmd->InPass && Slot < RHI_MAX_COMPUTE_BUFFERS);
    DASSERT(Buffer && (Buffer->Usage & BufferUsage_Storage) && Offset < Buffer->Size);

    uint32_t Alignment = RhiGetStorageBufferOffsetAlignment();
    DASSERT(!(Offset % Alignment));
    DASSERT(Buffer->Size - Offset <= RhiState->PhysDevProps.limits.maxStorageBufferRange);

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
    uint64_t ConstantsSize = RhiGetBufferSize(RhiState->ConstantsUniformBuffer);
    DASSERT(ConstantsEnd <= ConstantsSize);

    memcpy(RhiMapBuffer(RhiState->ConstantsUniformBuffer) + Cmd->DrawConstantHead, Data.Data, Data.Size);
}

static void
RhiCmdDispatch(rhi_cmdlist Cmd, uint32_t X, uint32_t Y, uint32_t Z)
{
    DASSERT(Cmd && !Cmd->InPass && Cmd->BoundComputePipeline && X && Y && Z);
    DASSERT(X <= 65535 && Y <= 65535 && Z <= 65535 && Cmd->DispatchCount < RhiState->Limits.MaxDrawCount);
    DASSERT(X <= RhiState->PhysDevProps.limits.maxComputeWorkGroupCount[0] &&
            Y <= RhiState->PhysDevProps.limits.maxComputeWorkGroupCount[1] &&
            Z <= RhiState->PhysDevProps.limits.maxComputeWorkGroupCount[2]);

    uint32_t ConstantsEnd = Cmd->DrawConstantHead + CbvOffset(RhiState->Limits.DrawConstantSize);
    uint64_t ConstantsSize = RhiGetBufferSize(RhiState->ConstantsUniformBuffer);
    DASSERT(ConstantsEnd <= ConstantsSize);

    rhi_compute_pipeline Pipeline = Cmd->BoundComputePipeline;
    VkDescriptorSetLayout Layouts[] = {RhiState->ComputeConstantsLayout, Pipeline->BuffersLayout,
                                       RhiState->ComputeAccelerationStructureLayout};

    VkDescriptorSet Sets[3];
    VkDescriptorSetAllocateInfo Allocate{};
    Allocate.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    Allocate.descriptorPool = Cmd->ComputeDescriptorPool;
    Allocate.descriptorSetCount = Pipeline->RayQuery ? 3 : 2;
    Allocate.pSetLayouts = Layouts;
    VK_CHECK(vkAllocateDescriptorSets(RhiState->Dev, &Allocate, Sets));

    VkDescriptorBufferInfo Constants{RhiState->ConstantsUniformBuffer->Buffer, 0, RhiState->Limits.DrawConstantSize};
    VkDescriptorBufferInfo Buffers[RHI_MAX_COMPUTE_BUFFERS];
    VkWriteDescriptorSet Writes[RHI_MAX_COMPUTE_BUFFERS + 2];
    Writes[0] = VkWriteDescriptorSet{};
    Writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    Writes[0].dstSet = Sets[0];
    Writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    Writes[0].descriptorCount = 1;
    Writes[0].pBufferInfo = &Constants;

    uint32_t Count = 1;

    for (uint32_t i = 0; i < RHI_MAX_COMPUTE_BUFFERS; ++i) {
        if (!(Pipeline->BufferMask & (1u << i)))
            continue;

        rhi_buffer Buffer = Cmd->ComputeBuffers[i];
        DASSERT(Buffer);

        RhiCmdTransitionBuffer(Cmd, Buffer, BufferState_ShaderWrite);
        Buffers[i] =
            VkDescriptorBufferInfo{Buffer->Buffer, Cmd->ComputeOffsets[i], Buffer->Size - Cmd->ComputeOffsets[i]};

        Writes[Count] = VkWriteDescriptorSet{};
        Writes[Count].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        Writes[Count].dstSet = Sets[1];
        Writes[Count].dstBinding = i;
        Writes[Count].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        Writes[Count].descriptorCount = 1;
        Writes[Count].pBufferInfo = &Buffers[i];
        ++Count;
    }

    VkWriteDescriptorSetAccelerationStructureKHR Acceleration{};

    if (Pipeline->RayQuery) {
        DASSERT(Cmd->ComputeAccelerationStructure && Cmd->ComputeAccelerationStructure->Built);

        Acceleration.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
        Acceleration.accelerationStructureCount = 1;
        Acceleration.pAccelerationStructures = &Cmd->ComputeAccelerationStructure->Structure;
        Writes[Count] = VkWriteDescriptorSet{};
        Writes[Count].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        Writes[Count].pNext = &Acceleration;
        Writes[Count].dstSet = Sets[2];
        Writes[Count].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        Writes[Count].descriptorCount = 1;
        ++Count;
    }

    vkUpdateDescriptorSets(RhiState->Dev, Count, Writes, 0, nullptr);
    vkCmdBindPipeline(Cmd->Cmdbuf, VK_PIPELINE_BIND_POINT_COMPUTE, Pipeline->Pipeline);
    vkCmdBindDescriptorSets(Cmd->Cmdbuf, VK_PIPELINE_BIND_POINT_COMPUTE, Pipeline->Layout, 0, 1, &Sets[0], 1,
                            &Cmd->DrawConstantHead);

    VkDescriptorSet Resources[] = {RhiState->TexturesDescriptorTable.Set, RhiState->SamplersDescriptorTable.Set, Sets[1],
                                   Pipeline->RayQuery ? Sets[2] : VK_NULL_HANDLE};

    vkCmdBindDescriptorSets(Cmd->Cmdbuf, VK_PIPELINE_BIND_POINT_COMPUTE, Pipeline->Layout, 1,
                            Pipeline->RayQuery ? 4 : 3, Resources, 0, nullptr);

    RhiState->Procs.vkCmdDispatch(Cmd->Cmdbuf, X, Y, Z);
    Cmd->DrawConstantHead += CbvOffset(RhiState->Limits.DrawConstantSize);
    ++Cmd->DispatchCount;
}
