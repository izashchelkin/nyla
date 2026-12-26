struct panel_draw
{
    float2   Center;
    float    Pitch;
    uint32_t TextureIndex;
    float3   Right;
    float    Perspective;
    float3   Down;
    int32_t  Columns;
    float3   Eye;
    int32_t  Rows;
    float4   Lights[4][8];
};

#define EMULATOR_SAMPLES (4 << 10)
#define PANEL_MARGIN 2
#define MAX_YAW 55
#define MAX_TILT 45
#define MIN_ZOOM 0.1f
#define MAX_ZOOM 16

struct panel_camera
{
    float  Yaw;
    float  Tilt;
    float  Zoom;
    float2 Pan;
};

static panel_camera DefaultCamera{22, 16, 1, float2{}};

struct emulator
{
    alloc                 Scratch;
    alloc                 Data;
    rhi_graphics_pipeline Pipeline;
    rhi_texture           Duty;
    rhi_buffer            Upload;
    uint32_t              TextureIndex;
    panel_camera          Camera;
    hub75_decoder         Decoder;
    mutex                 Mutex;
    thread                Reader;
    uint8_t*              Decoded;
    uint64_t              Refreshes;
    uint16_t              Samples[EMULATOR_SAMPLES];
};

static emulator Emulator{};

static void
EmulatorUsage()
{
    LOG("usage: <mcu> --gpio B - | emulator-hub75 [--width 32-128] [--colors 1-64] [--yaw -55..55] [--tilt -45..45] [--zoom 0.1-16]");
    LOG("  reads the panel pins as 16-bit samples from stdin; --colors is the firmware's passes per refresh");
    exit(1);
}

static int
EmulatorNumber(int Count, char** Values, int* I, int Min, int Max)
{
    if (*I + 1 >= Count)
        EmulatorUsage();

    *I += 1;
    char* End = nullptr;
    long Value = strtol(Values[*I], &End, 10);
    if (End == Values[*I] || *End || Value < Min || Value > Max)
        EmulatorUsage();

    return (int)Value;
}

static bool
EmulatorRead()
{
    hub75_decoder* Decoder = &Emulator.Decoder;
    size_t Count = fread(Emulator.Samples, sizeof(uint16_t), EMULATOR_SAMPLES, stdin);

    for (size_t I = 0; I < Count; ++I) {
        if (!Hub75Feed(Decoder, Emulator.Samples[I]))
            continue;

        MutexLock(&Emulator.Mutex);
        Hub75Resolve(Decoder, Emulator.Decoded);
        ++Emulator.Refreshes;
        MutexUnlock(&Emulator.Mutex);
    }

    if (Count)
        return true;

    if (Decoder->UnstableClocks)
        LOG("hub75: %u clock edges with changing data", Decoder->UnstableClocks);

    if (Decoder->BadLatches)
        LOG("hub75: %u latches after a clock count other than %u", Decoder->BadLatches, Decoder->Width);

    LOG("hub75: stream ended after %" PRIu64 " refreshes", Emulator.Refreshes);
    return false;
}

alignas(4) static uint8_t PanelVertexCode[] = {
#include RHI_SHADER(panel.vs.hlsl)
};

alignas(4) static uint8_t PanelPixelCode[] = {
#include RHI_SHADER(panel.ps.hlsl)
};

static void
EmulatorInit(int Count, char** Values, uint32_t MaxPitch, uint32_t MaxSpan)
{
    uint32_t Width = 64;
    uint32_t Colors = 16;
    Emulator.Camera = DefaultCamera;

    for (int I = 1; I < Count; ++I) {
        if (!strcmp(Values[I], "--width")) {
            Width = EmulatorNumber(Count, Values, &I, 32, HUB75_MAX_WIDTH);
        } else if (!strcmp(Values[I], "--colors")) {
            Colors = EmulatorNumber(Count, Values, &I, 1, 64);
        } else if (!strcmp(Values[I], "--yaw")) {
            Emulator.Camera.Yaw = (float)EmulatorNumber(Count, Values, &I, -MAX_YAW, MAX_YAW);
        } else if (!strcmp(Values[I], "--tilt")) {
            Emulator.Camera.Tilt = (float)EmulatorNumber(Count, Values, &I, -MAX_TILT, MAX_TILT);
        } else if (!strcmp(Values[I], "--zoom")) {
            if (++I >= Count)
                EmulatorUsage();

            char* End = nullptr;
            float Zoom = strtof(Values[I], &End);
            if (End == Values[I] || *End || !(Zoom >= MIN_ZOOM && Zoom <= MAX_ZOOM))
                EmulatorUsage();

            Emulator.Camera.Zoom = Zoom;
        } else {
            EmulatorUsage();
        }
    }

    StdioBinary(stdin);

    uint32_t Pitch = MIN(MaxPitch, MaxSpan / Width);
    window_config Window{"HUB75 emulator", (Width + 2 * PANEL_MARGIN) * Pitch,
                         (HUB75_HEIGHT + 2 * PANEL_MARGIN) * Pitch, false, false};
    WinConfigure(&Window);

    uint64_t Pixels = (uint64_t)Width * HUB75_HEIGHT;
    Emulator.Scratch = AllocAlloc(32 << 20);
    Emulator.Data = AllocAlloc(Pixels * 3 * (sizeof(uint32_t) + 1) + (4 << 10));
    Emulator.Decoder.Width = Width;
    Emulator.Decoder.Period = ((uint64_t)Width * 2 + 2) * HUB75_HALF * Colors;
    Emulator.Decoder.On = PUSH_ALLOC(&Emulator.Data, uint32_t, Pixels * 3);
    Emulator.Decoded = PUSH_ALLOC(&Emulator.Data, uint8_t, Pixels * 3);
    MutexInit(&Emulator.Mutex);

    rhi_init_desc Rhi{};
    Rhi.Limits.CmdListsCount = 1;
    Rhi.Limits.BuffersCount = 5 + RHI_READBACK_BUFFERS;
    Rhi.Limits.ConstantBufferViewsCount = 4;
    Rhi.Limits.TexturesCount = RHI_OUTPUT_SLOTS + 1;
    Rhi.Limits.DepthStencilViewsCount = 1;
    Rhi.Limits.RenderTargetViewsCount = RHI_OUTPUT_SLOTS;
    Rhi.Limits.SampledTextureViewsCount = 1;
    Rhi.Limits.SamplersCount = 1;
    Rhi.Limits.ShadersCount = 2;
    Rhi.Limits.GraphicsPipelinesCount = 1;
    Rhi.Limits.ComputePipelinesCount = 1;
    Rhi.Limits.AccelerationStructuresCount = 1;
    Rhi.Limits.MaxDrawCount = 2;
    Rhi.Limits.MaxPassCount = 1;
    Rhi.Limits.FrameConstantSize = 64;
    Rhi.Limits.PassConstantSize = 64;
    Rhi.Limits.DrawConstantSize = sizeof(panel_draw);
    RhiBootstrap(&Emulator.Scratch, &Rhi);

    rhi_shader Vertex = RhiCreateShader(Shader_Vertex, byteview{PanelVertexCode, sizeof(PanelVertexCode)});
    rhi_shader Pixel = RhiCreateShader(Shader_Pixel, byteview{PanelPixelCode, sizeof(PanelPixelCode)});
    rhi_texture_format Format = B8G8R8A8_sRGB;
    Emulator.Pipeline = RhiCreateGraphicsPipeline(&Emulator.Scratch, "Panel", Vertex, Pixel, nullptr, 0, nullptr, 0,
                                                  &Format, 1, Pipeline_NoBlend, TextureFormatNone);

    Emulator.Duty = RhiCreateTexture("Duty", Width, HUB75_HEIGHT, 1, MemoryUsage_GpuOnly,
                                     (rhi_texture_usage)(TextureUsage_TransferDst | TextureUsage_ShaderSampled),
                                     R8G8B8A8_UNORM);
    rhi_sampled_texture_view View = RhiCreateSampledTextureView("Duty", Emulator.Duty, TextureFormatNone);
    Emulator.TextureIndex = RhiGetSampledTextureIndex(View);
    uint64_t Bytes = RhiGetTextureCopyBufferSize(R8G8B8A8_UNORM, Width, HUB75_HEIGHT);
    Emulator.Upload = RhiCreateBuffer("DutyUpload", Bytes, BufferUsage_CopySrc, MemoryUsage_CpuToGpu);
}

static panel_draw
PanelProjection(rhi_texture_info Info)
{
    panel_camera* Camera = &Emulator.Camera;
    float Yaw = Camera->Yaw * (float)(PI / 180);
    float Tilt = Camera->Tilt * (float)(PI / 180);

    panel_draw Draw{};
    Draw.TextureIndex = Emulator.TextureIndex;
    Draw.Columns = (int32_t)Emulator.Decoder.Width;
    Draw.Rows = HUB75_HEIGHT;
    Draw.Right = float3{cosf(Yaw), 0, -sinf(Yaw)};
    Draw.Down = float3{sinf(Yaw) * sinf(Tilt), cosf(Tilt), cosf(Yaw) * sinf(Tilt)};
    Draw.Eye = float3{sinf(Yaw) * cosf(Tilt), -sinf(Tilt), cosf(Yaw) * cosf(Tilt)};
    Draw.Perspective = MIN(1.0f, 25 * (1 - Draw.Eye.z)) / (3 * MAX(Draw.Columns, Draw.Rows));

    float2 Low{};
    float2 High{};
    for (int I = 0; I < 8; ++I) {
        float3 Corner{Draw.Columns * (I & 1 ? 0.5f : -0.5f), Draw.Rows * (I & 2 ? 0.5f : -0.5f),
                      I & 4 ? 1.0f : -2.5f};
        float2 Screen = float2{DotFv3(Draw.Right, Corner), DotFv3(Draw.Down, Corner)} /
                        (1 - DotFv3(Draw.Eye, Corner) * Draw.Perspective);
        Low.x = MIN(Low.x, Screen.x);
        Low.y = MIN(Low.y, Screen.y);
        High.x = MAX(High.x, Screen.x);
        High.y = MAX(High.y, Screen.y);
    }

    float2 Size{(float)Info.Width, (float)Info.Height};
    Low -= float2{9, 7};
    High += float2{9, 18};
    float2 Extent = High - Low;
    Draw.Pitch = Camera->Zoom * MIN(Size.x / Extent.x, Size.y / Extent.y);
    float2 Limit = (Extent * Draw.Pitch / Size - float2{1, 1}) * 0.5f;
    Camera->Pan.x = Limit.x > 0 ? CLAMP(Camera->Pan.x, -Limit.x, Limit.x) : 0;
    Camera->Pan.y = Limit.y > 0 ? CLAMP(Camera->Pan.y, -Limit.y, Limit.y) : 0;
    Draw.Center = Size * (float2{0.5f, 0.5f} + Camera->Pan) - (High + Low) * (0.5f * Draw.Pitch);
    return Draw;
}

static void
EmulatorRender(rhi_cmdlist Cmd, rhi_render_target_view View, rhi_texture Target)
{
    RewindAlloc(&Emulator.Scratch);

    panel_draw Draw = PanelProjection(RhiGetTextureInfo(Target));
    uint32_t Columns = Emulator.Decoder.Width;
    uint32_t Stride = RhiGetTextureCopyRowPitch(R8G8B8A8_UNORM, Columns);
    uint8_t* Data = RhiMapBuffer(Emulator.Upload);
    MutexLock(&Emulator.Mutex);
    uint8_t* Rgb = Emulator.Decoded;
    for (uint32_t Y = 0; Y < HUB75_HEIGHT; ++Y) {
        uint32_t* Row = (uint32_t*)(Data + Y * Stride);
        for (uint32_t X = 0; X < Columns; ++X) {
            Row[X] = Rgb[0] | Rgb[1] << 8 | Rgb[2] << 16;
            Draw.Lights[Y * 4 / HUB75_HEIGHT][X * 8 / Columns] +=
                float4{(float)Rgb[0], (float)Rgb[1], (float)Rgb[2], 0};
            Rgb += 3;
        }
    }
    MutexUnlock(&Emulator.Mutex);

    RhiUnmapBuffer(Emulator.Upload);
    RhiBufferMarkWritten(Emulator.Upload, 0, Stride * HUB75_HEIGHT);
    RhiCmdTransitionTexture(Cmd, Emulator.Duty, TextureState_TransferDst);
    RhiCmdCopyTexture(Cmd, Emulator.Duty, 0, Emulator.Upload, 0, Stride);
    RhiCmdTransitionTexture(Cmd, Emulator.Duty, TextureState_ShaderRead);

    RhiCmdTransitionTexture(Cmd, Target, TextureState_ColorTarget);
    RhiSetClearColor(0, 0, 0);
    RhiPassBegin("Hub75", &View, 1, nullptr, Pass_ClearColor);
    RhiSetDrawConstant(Cmd, BYTEVIEW(&Draw));
    RhiCmdBindGraphicsPipeline(Cmd, Emulator.Pipeline);
    RhiCmdDraw(Cmd, 3, 1, 0, 0);
    RhiPassEnd();
}
