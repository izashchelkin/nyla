static rhi_shader
RhiCreateShader(rhi_shader_stage Stage, byteview Data)
{
    rhi_shader_data* Shader = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.ShadersCount; ++i) {
        if (!(RhiState->Shaders[i].Flags & D3D12Flag_Used)) {
            Shader = &RhiState->Shaders[i];
            break;
        }
    }

    DASSERT(Shader, "d3d12 shader pool exhausted");

    memset(Shader, 0, sizeof(*Shader));
    Shader->Flags = D3D12Flag_Used;
    Shader->Stage = Stage;

    uint8_t* Bytes = PUSH_ALLOC(&PermanentAlloc, uint8_t, Data.Size);
    memcpy(Bytes, Data.Data, Data.Size);

    Shader->Bytecode.pShaderBytecode = Bytes;
    Shader->Bytecode.BytecodeLength = (SIZE_T)Data.Size;

    return Shader;
}

static void
RhiDestroyShader(rhi_shader Shader)
{
    *Shader = rhi_shader_data{};
}
