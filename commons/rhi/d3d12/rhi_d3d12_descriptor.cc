static void
WriteDescriptorTables(alloc* Scratch)
{
    (void)Scratch;
}

static D3D12_FILTER
ConvertFilterIntoD3D12Filter(rhi_filter MinFilter, rhi_filter MagFilter)
{
    uint32_t Filter = 0;

    if (MinFilter == FilterLinear)
        Filter |= 0x10;

    if (MagFilter == FilterLinear)
        Filter |= 0x04;

    if (MinFilter == FilterLinear)
        Filter |= 0x01;

    return (D3D12_FILTER)Filter;
}

static D3D12_TEXTURE_ADDRESS_MODE
ConvertSamplerAddressModeIntoD3D12AddressMode(rhi_sampler_address_mode Mode)
{
    return Mode == AddressRepeat ? D3D12_TEXTURE_ADDRESS_MODE_WRAP : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
}

static rhi_sampler
RhiCreateSampler(const char* Name, rhi_filter MinFilter, rhi_filter MagFilter, rhi_sampler_address_mode AddressModeU,
                 rhi_sampler_address_mode AddressModeV, rhi_sampler_address_mode AddressModeW, uint32_t MaxAnisotropy)
{
    rhi_sampler_data* Sampler = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.SamplersCount; ++i) {
        if (!(RhiState->Samplers[i].Flags & D3D12Flag_Used)) {
            Sampler = &RhiState->Samplers[i];
            break;
        }
    }

    DASSERT(Sampler, "d3d12 sampler pool exhausted");

    memset(Sampler, 0, sizeof(*Sampler));
    Sampler->Flags = D3D12Flag_Used;
    Sampler->Index = (uint32_t)(Sampler - RhiState->Samplers);
    Sampler->Cpu = SamplerCpuHandle(Sampler->Index);
    Sampler->Gpu = SamplerGpuHandle(Sampler->Index);

    if (MaxAnisotropy > 16)
        MaxAnisotropy = 16;

    bool Anisotropic = (MinFilter == FilterLinear && MagFilter == FilterLinear) && MaxAnisotropy > 1;

    D3D12_SAMPLER_DESC Desc{};
    Desc.Filter = Anisotropic ? D3D12_FILTER_ANISOTROPIC : ConvertFilterIntoD3D12Filter(MinFilter, MagFilter);
    Desc.AddressU = ConvertSamplerAddressModeIntoD3D12AddressMode(AddressModeU);
    Desc.AddressV = ConvertSamplerAddressModeIntoD3D12AddressMode(AddressModeV);
    Desc.AddressW = ConvertSamplerAddressModeIntoD3D12AddressMode(AddressModeW);
    Desc.MipLODBias = 0.0f;
    Desc.MaxAnisotropy = Anisotropic ? MaxAnisotropy : 1;
    Desc.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
    Desc.MinLOD = 0.0f;
    Desc.MaxLOD = D3D12_FLOAT32_MAX;

    RhiState->Dev->CreateSampler(&Desc, Sampler->Cpu);

    (void)Name;

    return Sampler;
}

static void
RhiDestroySampler(rhi_sampler Sampler)
{
    *Sampler = rhi_sampler_data{};
}
