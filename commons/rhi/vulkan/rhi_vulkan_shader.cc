#define SPV_MAX_INTERFACE_VARIABLES 128
#define SPV_MAX_SEMANTIC_LENGTH 64

enum
{
    SpvMagic = 0x07230203,
    SpvOpExtension = 10,
    SpvOpEntryPoint = 15,
    SpvOpVariable = 59,
    SpvOpDecorate = 71,
    SpvOpDecorateStringGoogle = 5632,
    SpvOpMemberDecorateStringGoogle = 5633,
    SpvExecutionModelVertex = 0,
    SpvExecutionModelFragment = 4,
    SpvExecutionModelCompute = 5,
    SpvStorageClassInput = 1,
    SpvStorageClassOutput = 3,
    SpvDecorationBuiltIn = 11,
    SpvDecorationLocation = 30,
    SpvDecorationHlslCounterBufferGoogle = 5634,
    SpvDecorationUserSemanticGoogle = 5635
};

struct spv_interface_variable
{
    uint32_t  Id;
    uint32_t  StorageClass;
    uint32_t* Location;
    char      Semantic[SPV_MAX_SEMANTIC_LENGTH];
    bool      IsBuiltIn;
};

struct spv_shader
{
    uint32_t*              Words;
    uint64_t               WordCount;
    rhi_shader_stage       Stage;
    spv_interface_variable Variables[SPV_MAX_INTERFACE_VARIABLES];
    uint64_t               VariableCount;
};

static uint32_t
FindLocationBySemantic(spv_shader* Shader, byteview Semantic, uint32_t StorageClass)
{
    DASSERT(Semantic.Size <= COUNT(((spv_interface_variable*)0)->Semantic));

    for (uint32_t i = 0; i < Shader->VariableCount; ++i) {
        spv_interface_variable* Var = &Shader->Variables[i];
        if (Var->StorageClass == StorageClass && !strncmp((char*)Semantic.Data, Var->Semantic, Semantic.Size)) {
            return *Var->Location;
        }
    }

    ASSERT_ALWAYS(false, "%.*s", Semantic.Size, Semantic.Data);

    return ~0u;
}

static spv_interface_variable*
FindOrAddSpvInterfaceVariable(spv_shader* Shader, uint32_t Id)
{
    for (uint64_t i = 0; i < Shader->VariableCount; ++i) {
        if (Shader->Variables[i].Id == Id)
            return &Shader->Variables[i];
    }

    DASSERT(Shader->VariableCount < SPV_MAX_INTERFACE_VARIABLES);

    spv_interface_variable* Ret = &Shader->Variables[Shader->VariableCount++];
    memset(Ret, 0, sizeof(*Ret));
    Ret->Id = Id;

    return Ret;
}

static void
ProcessSpvShader(spv_shader* Shader, const uint32_t* In, uint64_t InCount, uint32_t* Out)
{
    ASSERT_ALWAYS(InCount >= 5);
    ASSERT_ALWAYS(In[0] == SpvMagic);

    memset(Shader, 0, sizeof(*Shader));
    memcpy(Out, In, 5 * sizeof(uint32_t));

    uint64_t InAt = 5;
    uint64_t OutAt = 5;

    while (InAt < InCount) {
        uint32_t Instruction = In[InAt];
        uint32_t Op = Instruction & 0xffff;
        uint32_t WordCount = Instruction >> 16;
        bool KeepInstruction = true;

        ASSERT_ALWAYS(WordCount != 0);
        ASSERT_ALWAYS(InAt + WordCount <= InCount);

        switch (Op) {
        case SpvOpEntryPoint: {
            uint32_t ExecutionModel = In[InAt + 1];
            if (ExecutionModel == SpvExecutionModelVertex)
                Shader->Stage = Shader_Vertex;
            else if (ExecutionModel == SpvExecutionModelFragment)
                Shader->Stage = Shader_Pixel;
            else if (ExecutionModel == SpvExecutionModelCompute)
                Shader->Stage = Shader_Compute;
        } break;

        case SpvOpExtension: {
            const char* Name = (const char*)&In[InAt + 1];
            if (!strcmp(Name, "SPV_GOOGLE_decorate_string") || !strcmp(Name, "SPV_GOOGLE_hlsl_functionality1") ||
                !strcmp(Name, "SPV_GOOGLE_user_type"))
                KeepInstruction = false;
        } break;

        case SpvOpDecorate: {
            uint32_t Id = In[InAt + 1];
            uint32_t Decoration = In[InAt + 2];
            if (Decoration == SpvDecorationLocation) {
                spv_interface_variable* Variable = FindOrAddSpvInterfaceVariable(Shader, Id);

                Variable->Location = &Out[OutAt + 3];
            } else if (Decoration == SpvDecorationBuiltIn) {
                spv_interface_variable* Variable = FindOrAddSpvInterfaceVariable(Shader, Id);

                Variable->IsBuiltIn = true;
            }

            ASSERT_ALWAYS(Decoration != SpvDecorationHlslCounterBufferGoogle);
        } break;

        case SpvOpDecorateStringGoogle: {
            uint32_t Id = In[InAt + 1];
            uint32_t Decoration = In[InAt + 2];
            if (Decoration == SpvDecorationUserSemanticGoogle) {
                spv_interface_variable* Variable = FindOrAddSpvInterfaceVariable(Shader, Id);
                const char* Semantic = (const char*)&In[InAt + 3];
                uint64_t SemanticLength = (uint64_t)strlen(Semantic);

                DASSERT(SemanticLength < SPV_MAX_SEMANTIC_LENGTH);

                memcpy(Variable->Semantic, Semantic, SemanticLength + 1);
            }

            KeepInstruction = false;
        } break;

        case SpvOpMemberDecorateStringGoogle: {
            KeepInstruction = false;
        } break;

        case SpvOpVariable: {
            uint32_t Id = In[InAt + 2];
            uint32_t StorageClass = In[InAt + 3];
            if (StorageClass == SpvStorageClassInput || StorageClass == SpvStorageClassOutput) {
                spv_interface_variable* Variable = FindOrAddSpvInterfaceVariable(Shader, Id);

                Variable->StorageClass = StorageClass;
            }
        } break;
        }

        if (KeepInstruction) {
            memcpy(&Out[OutAt], &In[InAt], WordCount * sizeof(uint32_t));
            OutAt += WordCount;
        }

        InAt += WordCount;
    }

    Shader->Words = Out;
    Shader->WordCount = OutAt;
}

static bool
IsLinkable(spv_interface_variable* Var)
{
    return !Var->IsBuiltIn && Var->Semantic[0] != '\0';
}

static void
LinkSpvShaders(spv_shader* Left, spv_shader* Right)
{
    DASSERT(Left->Stage == Shader_Vertex);
    DASSERT(Right->Stage == Shader_Pixel);

    for (uint64_t i = 0; i < Right->VariableCount; ++i) {
        spv_interface_variable* VarRight = &Right->Variables[i];
        if (!IsLinkable(VarRight))
            continue;

        if (VarRight->StorageClass != SpvStorageClassInput)
            continue;

        ASSERT_ALWAYS(VarRight->Location);

        bool Linked = false;

        for (uint64_t j = 0; j < Left->VariableCount; ++j) {
            spv_interface_variable* VarLeft = &Left->Variables[j];
            if (!IsLinkable(VarLeft))
                continue;

            if (VarLeft->StorageClass != SpvStorageClassOutput)
                continue;

            ASSERT_ALWAYS(VarLeft->Location);

            if (strcmp(VarLeft->Semantic, VarRight->Semantic))
                continue;

            *VarRight->Location = *VarLeft->Location;

            Linked = true;
            break;
        }

        ASSERT_ALWAYS(Linked);
    }
}

static rhi_shader
RhiCreateShader(rhi_shader_stage Stage, byteview Data)
{
    ASSERT_ALWAYS(Data.Data && Data.Size >= 5 * sizeof(uint32_t) && Data.Size % sizeof(uint32_t) == 0,
                  "invalid SPIR-V bytecode size");

    rhi_shader_data* Shader = nullptr;

    for (uint32_t i = 0; i < RhiState->Limits.ShadersCount; ++i) {
        if (!(RhiState->Shaders[i].Flags & VulkanFlag_Used)) {
            Shader = &RhiState->Shaders[i];
            break;
        }
    }

    DASSERT(Shader, "vulkan shader pool exhausted");

    memset(Shader, 0, sizeof(*Shader));
    Shader->Flags = VulkanFlag_Used;

    Shader->SpvCount = Data.Size / sizeof(uint32_t);
    Shader->Spv = PUSH_ALLOC(&PermanentAlloc, uint32_t, Shader->SpvCount);
    memcpy(Shader->Spv, Data.Data, Data.Size);

    return Shader;
}

static void
RhiDestroyShader(rhi_shader Shader)
{
    *Shader = rhi_shader_data{};
}
