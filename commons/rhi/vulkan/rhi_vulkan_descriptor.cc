static void
WriteDescriptorTables(alloc* Scratch)
{
    uint8_t* ScratchMark = Scratch->At;
    uint64_t Capacity = (uint64_t)RhiState->Limits.SampledTextureViewsCount + RhiState->Limits.SamplersCount;
    DASSERT(Capacity <= UINT32_MAX, "descriptor table is too large");

    VkWriteDescriptorSet* Writes = PUSH_ALLOC(Scratch, VkWriteDescriptorSet, Capacity);
    VkDescriptorImageInfo* Infos = PUSH_ALLOC(Scratch, VkDescriptorImageInfo, Capacity);
    uint32_t Count = 0;

    for (uint32_t i = 0; i < RhiState->Limits.SampledTextureViewsCount; ++i) {
        rhi_texture_view View = &RhiState->SampledTextureViews[i];
        if (!(View->Flags & VulkanFlag_Used) || View->Flags & VulkanFlag_DescriptorWritten)
            continue;

        Infos[Count] = VkDescriptorImageInfo{};
        Infos[Count].imageView = View->ImageView;
        Infos[Count].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        Writes[Count] = VkWriteDescriptorSet{};
        Writes[Count].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        Writes[Count].dstSet = RhiState->TexturesDescriptorTable.Set;
        Writes[Count].dstBinding = 0;
        Writes[Count].dstArrayElement = i;
        Writes[Count].descriptorCount = 1;
        Writes[Count].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        Writes[Count].pImageInfo = &Infos[Count];
        ++Count;
        View->Flags |= VulkanFlag_DescriptorWritten;
    }

    for (uint32_t i = 0; i < RhiState->Limits.SamplersCount; ++i) {
        rhi_sampler Sampler = &RhiState->Samplers[i];
        if (!(Sampler->Flags & VulkanFlag_Used) || Sampler->Flags & VulkanFlag_DescriptorWritten)
            continue;

        Infos[Count] = VkDescriptorImageInfo{};
        Infos[Count].sampler = Sampler->Sampler;
        Writes[Count] = VkWriteDescriptorSet{};
        Writes[Count].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        Writes[Count].dstSet = RhiState->SamplersDescriptorTable.Set;
        Writes[Count].dstBinding = 0;
        Writes[Count].dstArrayElement = i;
        Writes[Count].descriptorCount = 1;
        Writes[Count].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        Writes[Count].pImageInfo = &Infos[Count];
        ++Count;
        Sampler->Flags |= VulkanFlag_DescriptorWritten;
    }

    if (Count)
        vkUpdateDescriptorSets(RhiState->Dev, Count, Writes, 0, nullptr);

    Scratch->At = ScratchMark;
}
