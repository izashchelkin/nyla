static rhi_shader
RhiCreateShader(rhi_shader_stage Stage, byteview Data)
{
    DASSERT(Data.Data && Data.Size && (Stage == Shader_Vertex || Stage == Shader_Pixel || Stage == Shader_Compute));

    rhi_shader Shader = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.ShadersCount; ++i) {
        if (!RhiState->Shaders[i].Function) {
            Shader = &RhiState->Shaders[i];
            break;
        }
    }

    DASSERT(Shader, "Metal shader pool exhausted");

    NSError* Error = nil;
    id<MTLLibrary> Library = nil;

    if (Data.Size >= 4 && !memcmp(Data.Data, "MTLB", 4)) {
        dispatch_data_t Bytes = dispatch_data_create(
            Data.Data, Data.Size, dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), DISPATCH_DATA_DESTRUCTOR_DEFAULT);

        Library = [RhiState->Dev newLibraryWithData:Bytes error:&Error];
        dispatch_release(Bytes);
    } else {
        NSString* Source = [[NSString alloc] initWithBytes:Data.Data length:Data.Size encoding:NSUTF8StringEncoding];
        ASSERT_ALWAYS(Source, "Metal shader must be UTF-8 MSL source or a metallib");

        Library = [RhiState->Dev newLibraryWithSource:Source options:nil error:&Error];
        [Source release];
    }

    MetalCheck(Library, Error);

    MTLFunctionType Type = Stage == Shader_Vertex  ? MTLFunctionTypeVertex
                           : Stage == Shader_Pixel ? MTLFunctionTypeFragment
                                                   : MTLFunctionTypeKernel;

    for (NSString* Name in Library.functionNames) {
        id<MTLFunction> Function = [Library newFunctionWithName:Name];
        if (Function.functionType == Type) {
            ASSERT_ALWAYS(!Shader->Function,
                          "Metal shader library must contain exactly one function for the requested stage");

            Shader->Function = Function;
        } else {
            [Function release];
        }
    }

    [Library release];
    MetalCheck(Shader->Function, nil);

    return Shader;
}

static void
RhiDestroyShader(rhi_shader Shader)
{
    [Shader->Function release];
    *Shader = rhi_shader_data{};
}

static rhi_sampler
RhiCreateSampler(const char* Name, rhi_filter MinFilter, rhi_filter MagFilter, rhi_sampler_address_mode AddressU,
                 rhi_sampler_address_mode AddressV, rhi_sampler_address_mode AddressW, uint32_t MaxAnisotropy)
{
    rhi_sampler Sampler = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.SamplersCount; ++i) {
        if (!RhiState->Samplers[i].Sampler) {
            Sampler = &RhiState->Samplers[i];
            break;
        }
    }

    DASSERT(Sampler, "Metal sampler pool exhausted");

    MTLSamplerDescriptor* Desc = [[MTLSamplerDescriptor alloc] init];
    Desc.minFilter = MinFilter == FilterLinear ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest;
    Desc.magFilter = MagFilter == FilterLinear ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest;
    Desc.mipFilter = MinFilter == FilterLinear ? MTLSamplerMipFilterLinear : MTLSamplerMipFilterNearest;
    Desc.sAddressMode = AddressU == AddressRepeat ? MTLSamplerAddressModeRepeat : MTLSamplerAddressModeClampToEdge;
    Desc.tAddressMode = AddressV == AddressRepeat ? MTLSamplerAddressModeRepeat : MTLSamplerAddressModeClampToEdge;
    Desc.rAddressMode = AddressW == AddressRepeat ? MTLSamplerAddressModeRepeat : MTLSamplerAddressModeClampToEdge;
    Desc.maxAnisotropy = MinFilter == FilterLinear && MagFilter == FilterLinear ? CLAMP(MaxAnisotropy, 1u, 16u) : 1;
    Desc.supportArgumentBuffers = YES;
#if RHI_NAMES
    Desc.label = MetalString(Name);
#endif
    Sampler->Sampler = [RhiState->Dev newSamplerStateWithDescriptor:Desc];
    [Desc release];
    MetalCheck(Sampler->Sampler, nil);
    Sampler->DescriptorDirty = true;

    return Sampler;
}

static void
RhiDestroySampler(rhi_sampler Sampler)
{
    [Sampler->Sampler release];
    *Sampler = rhi_sampler_data{};
    Sampler->DescriptorDirty = true;
}
