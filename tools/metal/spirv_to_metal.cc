#define INCLUDE_SPIRV_CROSS
#include "commons/includer.cc"

static spvc_context Context;

static void
Check(spvc_result Result)
{
    if (Result != SPVC_SUCCESS) {
        fprintf(stderr, "SPIRV-Cross: %s\n", Context ? spvc_context_get_last_error_string(Context) : "context creation failed");
        exit(1);
    }
}

static void
Bind(spvc_compiler Compiler, SpvExecutionModel Stage, unsigned Set, unsigned Binding,
     unsigned Buffer, unsigned Count)
{
    spvc_msl_resource_binding_2 Resource{};
    spvc_msl_resource_binding_init_2(&Resource);
    Resource.stage       = Stage;
    Resource.desc_set    = Set;
    Resource.binding     = Binding;
    Resource.msl_buffer  = Buffer;
    Resource.msl_texture = 0;
    Resource.msl_sampler = 0;
    Resource.count       = Count;
    Check(spvc_compiler_msl_add_resource_binding_2(Compiler, &Resource));
}

int
main(int Count, char** Args)
{
    if (Count != 3) {
        fprintf(stderr, "usage: spirv_to_metal input.spv output.metal\n");
        return 1;
    }

    wchar_t Buffer[SHARE_PATH_CAPACITY];
    alloc Scratch = CreateAllocAt(Buffer, sizeof(Buffer));
    uint8_t* Data = nullptr;
    uint64_t Size = 0;
    if (!FileMap(&Scratch, Args[1], &Data, &Size) || Size % sizeof(SpvId)) {
        fprintf(stderr, "cannot read SPIR-V words from %s\n", Args[1]);
        return 1;
    }

    Check(spvc_context_create(&Context));
    spvc_parsed_ir Ir = nullptr;
    Check(spvc_context_parse_spirv(Context, (SpvId*)Data, Size / sizeof(SpvId), &Ir));
    FileUnmap(Data, Size);

    spvc_compiler Compiler = nullptr;
    Check(spvc_context_create_compiler(Context, SPVC_BACKEND_MSL, Ir, SPVC_CAPTURE_MODE_TAKE_OWNERSHIP, &Compiler));
    spvc_compiler_options Options = nullptr;
    Check(spvc_compiler_create_compiler_options(Compiler, &Options));
    Check(spvc_compiler_options_set_uint(Options, SPVC_COMPILER_OPTION_MSL_VERSION, SPVC_MAKE_MSL_VERSION(2, 3, 0)));
    Check(spvc_compiler_options_set_bool(Options, SPVC_COMPILER_OPTION_MSL_ARGUMENT_BUFFERS, SPVC_TRUE));
    Check(spvc_compiler_options_set_uint(Options, SPVC_COMPILER_OPTION_MSL_ARGUMENT_BUFFERS_TIER, 2));
    Check(spvc_compiler_install_compiler_options(Compiler, Options));
    Check(spvc_compiler_msl_add_discrete_descriptor_set(Compiler, 0));
    SpvExecutionModel Stage = spvc_compiler_get_execution_model(Compiler);
    for (unsigned i = 0; i < 3; ++i)
        Bind(Compiler, Stage, 0, i, i, 1);
    Bind(Compiler, Stage, 1, SPVC_MSL_ARGUMENT_BUFFER_BINDING, 3, 1);
    Bind(Compiler, Stage, 2, SPVC_MSL_ARGUMENT_BUFFER_BINDING, 4, 1);
    Bind(Compiler, Stage, 1, 0, 3, 256);
    Bind(Compiler, Stage, 2, 0, 4, 8);
    if (Stage == SpvExecutionModelVertex) {
        spvc_resources Resources = nullptr;
        Check(spvc_compiler_create_shader_resources(Compiler, &Resources));
        const spvc_reflected_resource* Inputs = nullptr;
        size_t InputCount = 0;
        Check(spvc_resources_get_resource_list_for_type(Resources, SPVC_RESOURCE_TYPE_STAGE_INPUT, &Inputs, &InputCount));
        for (size_t i = 0; i < InputCount; ++i) {
            const char* Semantic = spvc_compiler_get_decoration_string(Compiler, Inputs[i].id, SpvDecorationHlslSemanticGOOGLE);
            if (!Semantic || !Semantic[0]) {
                fprintf(stderr, "missing HLSL semantic: %s\n", Inputs[i].name);
                return 1;
            }
            spvc_compiler_set_name(Compiler, Inputs[i].id, Semantic);
        }
    }

    const char* Source = nullptr;
    Check(spvc_compiler_compile(Compiler, &Source));

    FILE* Output = fopen(Args[2], "wb");
    if (!Output) {
        perror(Args[2]);
        return 1;
    }

    size_t Length = strlen(Source);
    bool Written = fwrite(Source, 1, Length, Output) == Length;
    int CloseResult = fclose(Output);
    return Written && CloseResult == 0 ? 0 : 1;
}
