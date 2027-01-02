static void
UiRenderSetFont(ui_context* Ui, rhi_sampled_texture_view View, ui_font* Font)
{
    DASSERT((View != nullptr) == (Font != nullptr));

    UiSetFont(Ui, Font);

    rhi_sampled_texture_view ActiveView = View ? View : Ui->AtlasView;
    DASSERT(ActiveView);

    Ui->AtlasIndex = RhiGetSampledTextureIndex(ActiveView);
}

static rhi_graphics_pipeline
UiRenderCreatePipeline(ui_context* Ui, rhi_texture_format ColorFormat, rhi_texture_format DepthFormat)
{
    rhi_vertex_binding_desc Binding{0, sizeof(ui_vertex), PerVertex};
    rhi_vertex_attribute_desc Attributes[] = {
        rhi_vertex_attribute_desc{0, "POSITION"_s, R32G32Float, offsetof(ui_vertex, Position)},
        rhi_vertex_attribute_desc{0, "TEXCOORD"_s, R32G32Float, offsetof(ui_vertex, UV)},
        rhi_vertex_attribute_desc{0, "COLOR"_s, R32Uint, offsetof(ui_vertex, Color)},
        rhi_vertex_attribute_desc{0, "RECT"_s, R32G32B32A32Float, offsetof(ui_vertex, Rect)},
        rhi_vertex_attribute_desc{0, "SHAPE"_s, R32G32B32A32Float, offsetof(ui_vertex, Shape)},
    };

    return RhiCreateGraphicsPipeline(&Ui->Scratch, "Ui", Ui->VertexShader, Ui->PixelShader, &Binding, 1, Attributes,
                                     COUNT(Attributes), &ColorFormat, 1, Pipeline_DualSourceBlend, DepthFormat);
}

static void
UiRenderBootstrap(ui_context* Ui, rhi_texture_format ColorFormat, rhi_texture_format DepthFormat)
{
    Ui->VertexBuffer = RhiCreateBuffer("UiVertices", (uint64_t)Ui->MaxVertices * sizeof(ui_vertex), BufferUsage_Vertex,
                                       MemoryUsage_CpuToGpu);

    Ui->IndexBuffer = RhiCreateBuffer("UiIndices", (uint64_t)Ui->MaxIndices * sizeof(uint32_t), BufferUsage_Index,
                                      MemoryUsage_CpuToGpu);

    Ui->VertexShader = RhiCreateShader(Shader_Vertex, byteview{UiVertexCode, sizeof(UiVertexCode)});
    Ui->PixelShader = RhiCreateShader(Shader_Pixel, byteview{UiPixelCode, sizeof(UiPixelCode)});
    Ui->Pipeline = UiRenderCreatePipeline(Ui, ColorFormat, DepthFormat);

    Ui->AtlasTexture =
        RhiCreateTexture("UiFont", UI_FONT_ATLAS_W, UI_FONT_ATLAS_H, 1, MemoryUsage_GpuOnly,
                         (rhi_texture_usage)(TextureUsage_TransferDst | TextureUsage_ShaderSampled), R8_UNORM);

    Ui->AtlasView = RhiCreateSampledTextureView("UiFontView", Ui->AtlasTexture, TextureFormatNone);
    Ui->Sampler = RhiCreateSampler("UiFontSampler", FilterLinear, FilterLinear, AddressClampToEdge, AddressClampToEdge,
                                   AddressClampToEdge, 1);

    uint8_t* SavedAt = Ui->Scratch.At;
    uint32_t Size = UI_FONT_ATLAS_W * UI_FONT_ATLAS_H;
    uint8_t* Pixels = PUSH_ALLOC(&Ui->Scratch, uint8_t, Size);
    UiBuildFontAtlas(Pixels, UI_FONT_ATLAS_W);

    rhi_texture_mip Mip{Pixels, Size, UI_FONT_ATLAS_W};
    Ui->AtlasUpload = RhiPrepareTextureUpload("UiFontStaging", R8_UNORM, UI_FONT_ATLAS_W, UI_FONT_ATLAS_H, &Mip, 1);
    Ui->Scratch.At = SavedAt;

    Ui->AtlasIndex = RhiGetSampledTextureIndex(Ui->AtlasView);
    Ui->SamplerIndex = RhiGetSamplerIndex(Ui->Sampler);
}

static void
UiRenderUpload(ui_context* Ui, rhi_cmdlist Cmd)
{
    if (!Ui->AtlasUploaded) {
        RhiCmdUploadTexture(Cmd, Ui->AtlasTexture, &Ui->AtlasUpload, TextureState_ShaderRead);

        Ui->AtlasUploaded = true;
    }

    if (Ui->VertexCount == 0)
        return;

    uint64_t VertexBytes = (uint64_t)Ui->VertexCount * sizeof(ui_vertex);
    uint64_t IndexBytes = (uint64_t)Ui->IndexCount * sizeof(uint32_t);

    memcpy(RhiMapBuffer(Ui->VertexBuffer), Ui->Vertices, VertexBytes);
    RhiUnmapBuffer(Ui->VertexBuffer);
    RhiBufferMarkWritten(Ui->VertexBuffer, 0, (uint32_t)VertexBytes);

    memcpy(RhiMapBuffer(Ui->IndexBuffer), Ui->Indices, IndexBytes);
    RhiUnmapBuffer(Ui->IndexBuffer);
    RhiBufferMarkWritten(Ui->IndexBuffer, 0, (uint32_t)IndexBytes);

    RhiCmdTransitionBuffer(Cmd, Ui->VertexBuffer, BufferState_Vertex);
    RhiCmdTransitionBuffer(Cmd, Ui->IndexBuffer, BufferState_Index);
}

static void
UiRenderDraw(ui_context* Ui, rhi_cmdlist Cmd)
{
    if (Ui->IndexCount == 0)
        return;

    RhiSetDrawConstant(Cmd, BYTEVIEW(&Ui->Draw));
    RhiCmdBindGraphicsPipeline(Cmd, Ui->Pipeline);

    uint64_t Offset = 0;
    RhiCmdBindVertexBuffers(&Ui->Scratch, Cmd, 0, &Ui->VertexBuffer, 1, &Offset);
    RhiCmdBindIndexBuffer(Cmd, Ui->IndexBuffer, 0);
    RhiCmdDrawIndexed(Cmd, Ui->IndexCount, 0, 1, 0, 0);
}

static float
UiTextureIndex(rhi_sampled_texture_view View)
{
    return (float)RhiGetSampledTextureIndex(View);
}

static void
UiImage(ui_context* Ui, rhi_sampled_texture_view View, float2 Size, float2 UV0, float2 UV1, uint32_t Tint)
{
    UiItemSize(Ui, Size);

    ui_rect R = UiItemRect(Ui);
    float Texture = UiTextureIndex(View);

    UiEmitQuad(Ui, float2{R.X, R.Y}, float2{R.X + R.W, R.Y + R.H}, UV0, UV1, Tint, Tint, Tint, Tint, 0.0f, 0.0f,
               UiQuad_Image, Texture);
}

static bool
UiImageButton(ui_context* Ui, const char* Label, rhi_sampled_texture_view View, float2 Size, float2 UV0, float2 UV1,
              uint32_t Tint)
{
    UiItemSize(Ui, Size);

    ui_rect R = UiItemRect(Ui);
    uint32_t Id = UiGetId(Ui, Label);
    bool Hot = false;
    bool Clicked = UiButtonBehavior(Ui, Id, R, &Hot, 0);
    uint32_t Color = Hot ? UiAlpha(Tint, 1.0f) : Tint;
    float Texture = UiTextureIndex(View);

    UiEmitQuad(Ui, float2{R.X, R.Y}, float2{R.X + R.W, R.Y + R.H}, UV0, UV1, Color, Color, Color, Color, 0.0f, 0.0f,
               UiQuad_Image, Texture);

    UiDrawFocusRing(Ui, R);

    return Clicked;
}
