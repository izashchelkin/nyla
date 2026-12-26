static void
RenderBootstrap(alloc* Scratch)
{
    rhi_init_desc Config{};
    Config.Limits.CmdListsCount = 1;
    Config.Limits.BuffersCount = 8 + 2 * BAR_FONT_SLOTS;
    Config.Limits.ConstantBufferViewsCount = 4;
    Config.Limits.TexturesCount = KMS_BUFFERS + 2 + 3 * BAR_FONT_SLOTS + MAX_BACKBUFFER_POOLS + MAX_WINDOWS;
    Config.Limits.DepthStencilViewsCount = 1;
    Config.Limits.RenderTargetViewsCount = KMS_BUFFERS;
    Config.Limits.SampledTextureViewsCount = 2 + 3 * BAR_FONT_SLOTS + MAX_BACKBUFFER_POOLS + MAX_WINDOWS;
    Config.Limits.SamplersCount = 2 + BAR_FONT_SLOTS;
    Config.Limits.ShadersCount = 6;
    Config.Limits.GraphicsPipelinesCount = 3;
    Config.Limits.ComputePipelinesCount = 1;
    Config.Limits.AccelerationStructuresCount = 1;
    Config.Limits.MaxDrawCount = MAX_WINDOWS + 3;
    Config.Limits.MaxPassCount = 2;
    Config.Limits.FrameConstantSize = 64;
    Config.Limits.PassConstantSize = 64;
    Config.Limits.DrawConstantSize = MAX(MAX(sizeof(window_draw), sizeof(ui_draw_constant)), sizeof(system_load_draw));
    RhiBootstrap(Scratch, &Config);
}

static void
RenderCreateOutput()
{
    rhi_texture_format Format = SCREEN_FORMAT;

    if (Kms) {
        KmsCreateOutputs(Wm->Outputs, Wm->OutputViews, Format);
        Wm->OutputsCount = KMS_BUFFERS;
        Wm->OutputExternal = true;
    } else {
        rhi_target Target = RhiCreateTarget("Output", Wm->Screen.Width, Wm->Screen.Height, Format,
                                            (rhi_texture_usage)(TextureUsage_ColorTarget | TextureUsage_TransferSrc));
        Wm->Outputs[0] = Target.Texture;
        Wm->OutputViews[0] = Target.Color;
        Wm->OutputsCount = 1;
    }

    Wm->ScreenDamage[0] = rect{0, 0, Wm->LogicalWidth, Wm->LogicalHeight};
    Wm->ScreenDamageCount = 1;

    uint64_t OutputBytes = RhiGetTextureCopyBufferSize(Format, Wm->Screen.Width, Wm->Screen.Height);

    Wm->StagingSize = 2 * OutputBytes;
    Wm->Staging = RhiCreateBuffer("Staging", Wm->StagingSize, BufferUsage_CopySrc, MemoryUsage_CpuToGpu);
    Wm->StagingData = RhiMapBuffer(Wm->Staging);

    Wm->OutputIndex = 0;
}

static void
RenderInit()
{
    rhi_texture_format Format = SCREEN_FORMAT;
    rhi_texture_usage ScreenUsage = (rhi_texture_usage)(TextureUsage_ShaderSampled | TextureUsage_TransferDst);
    RenderCreateOutput();

    Wm->WindowVertexShader = RhiCreateShader(Shader_Vertex, byteview{WindowVertexCode, sizeof(WindowVertexCode)});
    Wm->WindowPixelShader = RhiCreateShader(Shader_Pixel, byteview{WindowPixelCode, sizeof(WindowPixelCode)});
    Wm->WindowPipeline =
        RhiCreateGraphicsPipeline(&Wm->Scratch, "Window", Wm->WindowVertexShader, Wm->WindowPixelShader,
                                  nullptr, 0, nullptr, 0, &Format, 1, (rhi_pipeline_flags)0, TextureFormatNone);

    Wm->CursorTexture = RhiCreateTexture("Cursor", CURSOR_SIZE, CURSOR_SIZE, 1, MemoryUsage_GpuOnly, ScreenUsage, CLIENT_FORMAT);
    Wm->CursorView = RhiCreateSampledTextureView("Cursor", Wm->CursorTexture, TextureFormatNone);

    Wm->Sampler = RhiCreateSampler("Screen", FilterLinear, FilterLinear, AddressClampToEdge, AddressClampToEdge,
                                      AddressClampToEdge, 1);

    UiInit(&Wm->Ui, 8 << 10);
    UiRenderBootstrap(&Wm->Ui, Format, TextureFormatNone);

    Wm->SystemLoadVertexShader = RhiCreateShader(Shader_Vertex, byteview{SystemLoadVertexCode, sizeof(SystemLoadVertexCode)});
    Wm->SystemLoadPixelShader = RhiCreateShader(Shader_Pixel, byteview{SystemLoadPixelCode, sizeof(SystemLoadPixelCode)});
    rhi_vertex_binding_desc Binding{0, sizeof(system_load_sample), PerInstance};
    rhi_vertex_attribute_desc Attributes[] = {
        rhi_vertex_attribute_desc{0, "POSITION"_s, R32G32B32A32Float, offsetof(system_load_sample, A)},
        rhi_vertex_attribute_desc{0, "TEXCOORD"_s, R32G32B32A32Float, offsetof(system_load_sample, B)},
        rhi_vertex_attribute_desc{0, "NORMAL"_s, R32G32B32A32Float, offsetof(system_load_sample, C)},
        rhi_vertex_attribute_desc{0, "COLOR"_s, R32G32B32A32Float, offsetof(system_load_sample, D)},
    };
    Wm->SystemLoadPipeline =
        RhiCreateGraphicsPipeline(&Wm->Scratch, "Load", Wm->SystemLoadVertexShader, Wm->SystemLoadPixelShader, &Binding, 1,
                                  Attributes, COUNT(Attributes), &Format, 1, (rhi_pipeline_flags)0, TextureFormatNone);

    uint32_t SystemLoadBytes = SYSTEM_LOAD_HISTORY * (uint32_t)sizeof(system_load_sample);
    Wm->SystemLoadSamples = RhiCreateBuffer("Load", SystemLoadBytes, BufferUsage_Vertex, MemoryUsage_CpuToGpu);
    memset(RhiMapBuffer(Wm->SystemLoadSamples), 0, SystemLoadBytes);
    RhiUnmapBuffer(Wm->SystemLoadSamples);
    RhiBufferMarkWritten(Wm->SystemLoadSamples, 0, SystemLoadBytes);
    Wm->SystemLoadUploaded = UINT64_MAX;
}

static void
ScreenDamageAdd(rect Rect)
{
    RectListAdd(Wm->ScreenDamage, &Wm->ScreenDamageCount, COUNT(Wm->ScreenDamage),
                RectClip(Rect, Wm->LogicalWidth, Wm->LogicalHeight));
}

static bool
ScreenDamagePending(rect Rect)
{
    for (uint32_t i = 0; i < Wm->ScreenDamageCount; ++i) {
        if (RectsOverlap(Rect, Wm->ScreenDamage[i]))
            return true;
    }

    return false;
}

static rect
WindowDamageSince(surface_window* Window, uint32_t From)
{
    if (Window->Content - From > DAMAGE_HISTORY)
        return rect{0, 0, Window->Width, Window->Height};

    rect Damage{};
    for (uint32_t Content = From + 1; Content != Window->Content + 1; ++Content)
        Damage = RectUnion(Damage, Window->Damage[Content % DAMAGE_HISTORY]);

    return Damage;
}

static uint8_t*
WindowPixels(surface_window* Window)
{
    backbuffer_pool* Pool = FindBackbufferPool(Window->BackbufferPool);
    if (!Pool || Pool->Kind != BackbufferPoolKind_WaylandShm || !Window->Width || !Window->Height || Window->Stride < (uint64_t)Window->Width * 4)
        return nullptr;

    if (!MapBackbufferPool(Pool) || (uint64_t)Window->Offset + (uint64_t)Window->Stride * Window->Height > Pool->Mapped)
        return nullptr;

    return Pool->Data + Window->Offset;
}

static rhi_texture
WindowTexture(surface_window* Window)
{
    backbuffer_pool* Pool = FindBackbufferPool(Window->BackbufferPool);
    if (!Pool || Window->Width != Pool->Width || Window->Height != Pool->Height)
        return nullptr;

    return Pool->Texture;
}

static bool
PlacementExact(window_placement* Placement)
{
    float* Source = Placement->Source;

    return Source[2] == (float)Placement->LogicalWidth && Source[3] == (float)Placement->LogicalHeight &&
           Source[0] == floorf(Source[0]) && Source[1] == floorf(Source[1]);
}

static void
RenderPlaceWindow(surface_window* Window, int32_t X, int32_t Y, rect Clip)
{
    Window->Render.Positioned = true;
    Window->Render.X = X;
    Window->Render.Y = Y;

    if (!Window->Mapped || (!WindowPixels(Window) && !WindowTexture(Window)))
        return;

    window_placement* Placement = &Window->Render.Placement;
    *Placement = window_placement{};
    Placement->Handle = Window->Handle;
    Placement->X = X;
    Placement->Y = Y;
    Placement->Width = Window->Width;
    Placement->Height = Window->Height;
    WindowLogicalSize(Window, &Placement->LogicalWidth, &Placement->LogicalHeight);

    float Scale = (float)MAX(Window->Scale, 1);
    float* Source = Placement->Source;
    Source[2] = (float)Window->Width;
    Source[3] = (float)Window->Height;

    if (Window->SourceSet) {
        for (uint32_t i = 0; i < 4; ++i)
            Source[i] = Window->Source[i] * Scale;
    }

    rect Logical{X, Y, Placement->LogicalWidth, Placement->LogicalHeight};
    rect Visible = RectIntersect(Logical, RectClip(Clip, Wm->Screen.Width, Wm->Screen.Height));

    if (PlacementExact(Placement)) {
        rect Buffer{X - (int32_t)Source[0], Y - (int32_t)Source[1], Window->Width, Window->Height};
        Visible = RectIntersect(Visible, Buffer);
    }

    if (RectEmpty(Visible))
        return;

    Placement->Visible = Visible;
    Window->Render.Placed = true;
    Wm->Order[Wm->OrderCount++] = (uint16_t)(Window - Wm->Windows);
}

static void
RenderPlaceTree(surface_window* Window, int32_t X, int32_t Y, rect Clip)
{
    uint16_t Children[MAX_WINDOWS];
    uint32_t Count = 0;

    for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
        surface_window* Child = &Wm->Windows[i];
        if (!Child->Handle || Child->Render.Positioned || Child->Parent != Window ||
            Child->Kind != WindowKind_Child)
            continue;

        uint32_t At = Count;
        while (At > 0 && Wm->Windows[Children[At - 1]].SubZ > Child->SubZ) {
            Children[At] = Children[At - 1];
            --At;
        }

        Children[At] = (uint16_t)i;
        ++Count;
    }

    uint32_t Next = 0;
    for (; Next < Count && Wm->Windows[Children[Next]].SubZ < 0; ++Next) {
        surface_window* Child = &Wm->Windows[Children[Next]];
        RenderPlaceTree(Child, X + Child->SubX, Y + Child->SubY, Clip);
    }

    RenderPlaceWindow(Window, X, Y, Clip);

    for (; Next < Count; ++Next) {
        surface_window* Child = &Wm->Windows[Children[Next]];
        if (!Child->Render.Positioned)
            RenderPlaceTree(Child, X + Child->SubX, Y + Child->SubY, Clip);
    }
}

static void
RenderPlacePopups()
{
    rect Full{0, 0, Wm->LogicalWidth, Wm->LogicalHeight};
    for (uint32_t Pass = 0; Pass < MAX_POPUPS; ++Pass) {
        bool Progress = false;

        for (uint32_t i = 0; i < MAX_POPUPS; ++i) {
            popup* Popup = &Wm->Popups[i];
            surface_window* Window = Popup->Window;
            surface_window* Parent = Window ? Popup->Parent : nullptr;
            if (!Parent || Window->Render.Positioned || !Parent->Render.Positioned || OverviewCovers(Parent))
                continue;

            int32_t X = Parent->Render.X + Parent->Geometry.X + Popup->Rect.X - Window->Geometry.X;
            int32_t Y = Parent->Render.Y + Parent->Geometry.Y + Popup->Rect.Y - Window->Geometry.Y;
            RenderPlaceTree(Window, X, Y, Full);
            Progress = true;
        }

        if (!Progress)
            break;
    }
}

static void
RenderPlaceThumb(surface_window* Window, rect Thumb)
{
    rect Content = Window->Geometry;
    if (RectEmpty(Content))
        WindowLogicalSize(Window, &Content.Width, &Content.Height);

    if (RectEmpty(Content) || RectEmpty(Thumb))
        return;

    uint32_t First = Wm->OrderCount;
    RenderPlaceTree(Window, -Content.X, -Content.Y, rect{0, 0, Content.Width, Content.Height});

    float Width = (float)Content.Width;
    float Height = (float)Content.Height;
    float Scale = MIN(MIN((float)Thumb.Width / Width, (float)Thumb.Height / Height), 1.0f);
    int32_t X = Thumb.X + (int32_t)(((float)Thumb.Width - Width * Scale) * 0.5f);
    int32_t Y = Thumb.Y + (int32_t)(((float)Thumb.Height - Height * Scale) * 0.5f);

    for (uint32_t i = First; i < Wm->OrderCount; ++i) {
        window_placement* Placement = &Wm->Windows[Wm->Order[i]].Render.Placement;
        rect Logical = RectScale(rect{Placement->X, Placement->Y, Placement->LogicalWidth, Placement->LogicalHeight}, Scale);
        rect Visible = RectScale(Placement->Visible, Scale);

        Placement->X             = X + Logical.X;
        Placement->Y             = Y + Logical.Y;
        Placement->LogicalWidth  = Logical.Width;
        Placement->LogicalHeight = Logical.Height;
        Placement->Visible       = RectIntersect(rect{X + Visible.X, Y + Visible.Y, Visible.Width, Visible.Height},
                                                 rect{Placement->X, Placement->Y, Logical.Width, Logical.Height});
    }
}

static void
RenderPlaceWindows()
{
    Wm->OrderCount = 0;

    for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
        Wm->Windows[i].Render.Positioned = false;
        Wm->Windows[i].Render.Placed = false;
        Wm->Windows[i].Render.Drawn = false;
    }

    rect Screen{0, 0, Wm->LogicalWidth, Wm->LogicalHeight};
    if (Wm->Lock.Serial) {
        for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
            surface_window* Window = &Wm->Windows[i];
            if (Window->Handle && Window->Kind == WindowKind_Lock)
                RenderPlaceTree(Window, 0, 0, Screen);
        }

        return;
    }

    for (uint32_t Depth = 0; Depth <= 1; ++Depth) {
        for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
            surface_window* Window = &Wm->Windows[i];
            if (Window->Handle && Window->Kind == WindowKind_Panel && Window->Panel.Depth == Depth)
                RenderPlaceTree(Window, Window->SubX, Window->SubY, Screen);
        }
    }

    layout* Layout = &Wm->Layout;
    client_stack* Stack = LayoutActiveStack(Layout);

    if (Wm->Overview.Open) {
        for (uint16_t Id = 1; Id <= MAX_CLIENTS; ++Id) {
            surface_window* Window = LayoutClient(Layout, Id)->Used ? ClientFromId(Id)->Window : nullptr;
            if (Window)
                RenderPlaceThumb(Window, Wm->Overview.Thumbs[Id - 1]);
        }
    } else {
        for (uint32_t i = 0; i < Stack->ClientsCount; ++i) {
            uint16_t Id = Stack->Clients[i];
            layout_client* Client = LayoutClient(Layout, Id);
            surface_window* Window = ClientFromId(Id)->Window;
            if (!Client->Visible || !Window)
                continue;

            rect Content = LayoutContentRect(Client);
            RenderPlaceTree(Window, Content.X - Window->Geometry.X, Content.Y - Window->Geometry.Y, Content);
        }
    }

    RenderPlacePopups();

    rect Full{0, 0, Wm->LogicalWidth, Wm->LogicalHeight};
    for (uint32_t Depth = 2; Depth <= 3; ++Depth) {
        for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
            surface_window* Window = &Wm->Windows[i];
            if (Window->Handle && Window->Kind == WindowKind_Panel && Window->Panel.Depth == Depth)
                RenderPlaceTree(Window, Window->SubX, Window->SubY, Full);
        }
    }

    RenderPlacePopups();
}

static void
RenderUpdateHits()
{
    bool Changed = Wm->HitsCount != Wm->OrderCount;

    for (uint32_t i = 0; i < Wm->OrderCount; ++i) {
        surface_window* Window = &Wm->Windows[Wm->Order[i]];
        window_placement* Placement = &Window->Render.Placement;
        window_hit Hit{Window->Handle, Placement->X, Placement->Y, Placement->Visible};

        if (memcmp(&Wm->Hits[i], &Hit, sizeof(Hit))) {
            Wm->Hits[i] = Hit;
            Changed = true;
        }
    }

    Wm->HitsCount = Wm->OrderCount;
    Pointer->Dirty = Pointer->Dirty || Changed;
}

static void
RenderUploadCursor(rhi_cmdlist Cmd)
{
    surface_window* Window = Pointer->CursorWindow ? WindowFromHandle(Pointer->CursorWindow) : nullptr;
    uint8_t* Pixels = Window && Window->Mapped ? WindowPixels(Window) : nullptr;
    uint32_t Shown = Pixels ? Pointer->CursorWindow : 0;
    uint32_t Content = Pixels ? Window->Content : 0;

    if (Wm->CursorReady && Shown == Wm->CursorShown && Content == Wm->CursorShownContent)
        return;

    uint32_t Width = Pixels ? MIN(Window->Width, (uint32_t)CURSOR_SIZE) : (sizeof(CursorArrow[0]) - 1);
    uint32_t Height = Pixels ? MIN(Window->Height, (uint32_t)CURSOR_SIZE) : COUNT(CursorArrow);
    uint32_t PaddedWidth = MIN(Width + 1, (uint32_t)CURSOR_SIZE);
    uint32_t PaddedHeight = MIN(Height + 1, (uint32_t)CURSOR_SIZE);
    uint32_t Pitch = RhiGetTextureCopyRowPitch(CLIENT_FORMAT, PaddedWidth);

    for (uint32_t y = 0; y < PaddedHeight; ++y) {
        uint32_t* Out = (uint32_t*)(Wm->StagingData + (uint64_t)y * Pitch);
        uint32_t SourceY = MIN(y, Height - 1);

        for (uint32_t x = 0; x < PaddedWidth; ++x) {
            uint32_t SourceX = MIN(x, Width - 1);
            if (Pixels) {
                uint32_t Pixel = ((uint32_t*)(Pixels + (uint64_t)SourceY * Window->Stride))[SourceX];
                Out[x] = Window->Opaque ? Pixel | 0xFF000000u : Pixel;
            } else {
                char Cell = CursorArrow[SourceY][SourceX];
                Out[x] = Cell == 'X' ? 0xFF000000u : Cell == 'o' ? 0xFFFFFFFFu : 0;
            }
        }
    }

    RhiBufferMarkWritten(Wm->Staging, 0, Pitch * PaddedHeight);

    rhi_texture_copy_region Region{0, 0, 0, PaddedWidth, PaddedHeight, 0, Pitch};
    RhiCmdUploadTextureRegions(Cmd, Wm->CursorTexture, Wm->Staging, &Region, 1, TextureState_ShaderRead);

    Wm->StagingUsed = (uint64_t)Pitch * PaddedHeight;
    Wm->CursorReady = true;
    Wm->CursorShown = Shown;
    Wm->CursorShownContent = Content;
    Wm->CursorWidth = Width;
    Wm->CursorHeight = Height;
}

static void
CursorTakePosition()
{
    Wm->CursorX = (int32_t)Pointer->X;
    Wm->CursorY = (int32_t)Pointer->Y;
}

static rect
RenderCursorRect()
{
    if (Wm->CursorOnPlane || Pointer->CursorHidden || !Wm->CursorReady)
        return rect{};

    int32_t HotspotX = Wm->CursorShown ? Pointer->HotspotX : 0;
    int32_t HotspotY = Wm->CursorShown ? Pointer->HotspotY : 0;

    surface_window* Window = Wm->CursorShown ? WindowFromHandle(Wm->CursorShown) : nullptr;
    uint32_t Scale = Window ? (uint32_t)MAX(Window->Scale, 1) : 1;

    return rect{Wm->CursorX - HotspotX, Wm->CursorY - HotspotY, Wm->CursorWidth / Scale, Wm->CursorHeight / Scale};
}

static void
RenderCursorDamage()
{
    rect Rect = RenderCursorRect();
    bool Drawn = !RectEmpty(Rect);
    Wm->CursorDamageCount = 0;

    if (Drawn == Wm->CursorDrawn && !memcmp(&Rect, &Wm->CursorDrawnRect, sizeof(rect)) &&
        Wm->CursorShown == Wm->CursorDrawnWindow && Wm->CursorShownContent == Wm->CursorDrawnContent)
        return;

    rect Size{0, 0, Wm->LogicalWidth, Wm->LogicalHeight};
    RectListAdd(Wm->CursorDamage, &Wm->CursorDamageCount, COUNT(Wm->CursorDamage),
                RectIntersect(Wm->CursorDrawnRect, Size));
    RectListAdd(Wm->CursorDamage, &Wm->CursorDamageCount, COUNT(Wm->CursorDamage), RectIntersect(Rect, Size));

    Wm->CursorDrawn = Drawn;
    Wm->CursorDrawnRect = Rect;
    Wm->CursorDrawnWindow = Wm->CursorShown;
    Wm->CursorDrawnContent = Wm->CursorShownContent;
}

static uint32_t
WindowTaps(float Shrink)
{
    return (uint32_t)CLAMP(ceilf(Shrink * 0.5f), 1.0f, 8.0f);
}

static void
RenderDrawCursor(rhi_cmdlist Cmd)
{
    rect Rect = RenderCursorRect();
    if (RectEmpty(Rect))
        return;

    window_draw Draw{};
    Draw.Dst = float4{(float)Rect.X, (float)Rect.Y, (float)Rect.Width, (float)Rect.Height};
    Draw.UV = float4{0, 0, (float)Wm->CursorWidth / CURSOR_SIZE, (float)Wm->CursorHeight / CURSOR_SIZE};
    Draw.OutputSize = float2{(float)Wm->LogicalWidth, (float)Wm->LogicalHeight};
    Draw.TextureIndex = RhiGetSampledTextureIndex(Wm->CursorView);
    Draw.SamplerIndex = RhiGetSamplerIndex(Wm->Sampler);
    Draw.Taps = WindowTaps((float)Wm->CursorWidth / (float)Rect.Width * 120.0f / (float)ScreenScale(&Wm->Screen));

    rhi_rect Scissor{0, 0, Wm->Screen.Width, Wm->Screen.Height};
    RhiCmdSetScissor(Cmd, &Scissor);
    RhiCmdBindGraphicsPipeline(Cmd, Wm->WindowPipeline);
    RhiSetDrawConstant(Cmd, BYTEVIEW(&Draw));
    RhiCmdDraw(Cmd, 6, 1, 0, 0);

    surface_window* Window = Wm->CursorShown ? WindowFromHandle(Wm->CursorShown) : nullptr;
    if (Window)
        Window->Render.Drawn = true;
}

static void
CursorPlanePrepare()
{
    surface_window* Window = Pointer->CursorWindow ? WindowFromHandle(Pointer->CursorWindow) : nullptr;
    surface_window* View = Window && Window->Mapped ? Window : nullptr;
    uint8_t* Pixels = View ? WindowPixels(View) : nullptr;
    View = Pixels ? View : nullptr;

    cursor_plane_image Key{};
    Key.Window = View ? Pointer->CursorWindow : 0;
    Key.Content = View ? View->Content : 0;
    Key.HotspotX = View ? Pointer->HotspotX : 0;
    Key.HotspotY = View ? Pointer->HotspotY : 0;
    Key.Scale = View ? (uint32_t)MAX(View->Scale, 1) : 1;
    Key.Screen = ScreenScale(&Wm->Screen);
    Key.Hidden = Pointer->CursorHidden;
    if (Wm->CursorPlaneKnown && !memcmp(&Key, &Wm->CursorPlaneImage, sizeof(Key)))
        return;

    Wm->CursorPlaneKnown = true;
    Wm->CursorPlaneImage = Key;
    Wm->CursorPlaneSet = false;
    Wm->CursorPlaneFits = true;
    if (Key.Hidden)
        return;

    uint32_t SourceWidth = View ? MIN(View->Width, (uint32_t)CURSOR_SIZE) : (sizeof(CursorArrow[0]) - 1);
    uint32_t SourceHeight = View ? MIN(View->Height, (uint32_t)CURSOR_SIZE) : COUNT(CursorArrow);
    uint32_t Divisor = 120 * Key.Scale;
    uint32_t Width = MAX((SourceWidth * Key.Screen + Divisor / 2) / Divisor, 1u);
    uint32_t Height = MAX((SourceHeight * Key.Screen + Divisor / 2) / Divisor, 1u);
    Wm->CursorPlaneFits = Width <= Kms->CursorWidth && Height <= Kms->CursorHeight;
    if (!Wm->CursorPlaneFits)
        return;

    uint32_t Buffer = (Kms->CursorShown + 1) % KMS_CURSOR_BUFFERS;
    for (uint32_t Y = 0; Y < Kms->CursorHeight; ++Y) {
        uint32_t* Out = Kms->CursorPixels[Buffer] + (uint64_t)Y * Kms->CursorWidth;
        uint32_t SourceY = (2 * Y + 1) * SourceHeight / (2 * Height);

        for (uint32_t X = 0; X < Kms->CursorWidth; ++X) {
            uint32_t SourceX = (2 * X + 1) * SourceWidth / (2 * Width);
            uint32_t Pixel = 0;
            if (X < Width && Y < Height && View) {
                Pixel = ((uint32_t*)(Pixels + (uint64_t)SourceY * View->Stride))[SourceX];
                Pixel = View->Opaque ? Pixel | 0xFF000000u : Pixel >> 24 ? Pixel : 0;
            } else if (X < Width && Y < Height) {
                char Cell = CursorArrow[SourceY][SourceX];
                Pixel = Cell == 'X' ? 0xFF000000u : Cell == 'o' ? 0xFFFFFFFFu : 0;
            }

            Out[X] = Pixel;
        }
    }

    Wm->CursorPlaneBuffer = Buffer;
    Wm->CursorPlaneHotspotX = CLAMP(Key.HotspotX * (int32_t)Key.Screen / 120, 0, (int32_t)Width - 1);
    Wm->CursorPlaneHotspotY = CLAMP(Key.HotspotY * (int32_t)Key.Screen / 120, 0, (int32_t)Height - 1);
}

static bool
CaptureWantsCursor()
{
    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        capture_session* Session = &Wm->CaptureSessions[i];
        if (Session->Connection && Session->Cursor)
            return true;
    }

    return false;
}

static void
CursorPlaneCheck()
{
    bool Usable = Kms && Kms->CursorWidth && !Kms->CursorFailed && Kms->Active && Kms->Connected;
    bool Plane = Usable && !CaptureWantsCursor();
    if (Plane) {
        if (Wm->Stage != FrameStage_Upload && Wm->Stage != FrameStage_Capture)
            CursorPlanePrepare();

        Plane = Wm->CursorPlaneFits;
    }

    if (!Plane && Usable && !Kms->Modeset && (Wm->CursorOnPlane || Kms->CursorStale)) {
        Kms->CursorStale = true;
        if (!Kms->FlipPending && KmsCursor(DRM_MODE_CURSOR_BO, 0, 0, 0, 0, 0))
            Kms->CursorStale = false;
    }

    if (Plane != Wm->CursorOnPlane) {
        Wm->CursorOnPlane = Plane;
        Wm->CursorPlaneSet = false;
        Wm->RenderDirty = true;
    }

    bool Moved = Wm->CursorX != (int32_t)Pointer->X || Wm->CursorY != (int32_t)Pointer->Y;
    if (!Plane) {
        Wm->CursorScheduled = false;
        Wm->RenderDirty = Wm->RenderDirty || Moved;
        return;
    }

    if (Wm->CursorScheduled || (!Moved && Wm->CursorPlaneSet && !Kms->CursorStale))
        return;

    Wm->CursorScheduled = true;
    Wm->CursorAt = KmsCursorDueNs(PresentClockNs());
}

static void
CursorPlaneUpdate()
{
    Wm->CursorScheduled = false;
    if (!Wm->CursorOnPlane || !Kms->Active || Kms->Modeset || Kms->CursorFailed)
        return;

    CursorTakePosition();
    cursor_plane_image* Image = &Wm->CursorPlaneImage;
    bool Set = Wm->CursorPlaneSet && !Kms->CursorStale;
    if (Image->Hidden) {
        if (!Set && KmsCursor(DRM_MODE_CURSOR_BO, 0, 0, 0, 0, 0)) {
            Wm->CursorPlaneSet = true;
            Kms->CursorStale = false;
        }

        return;
    }

    int32_t X = (Wm->CursorX - Image->HotspotX) * (int32_t)Image->Screen / 120;
    int32_t Y = (Wm->CursorY - Image->HotspotY) * (int32_t)Image->Screen / 120;
    uint32_t Flags = Set ? DRM_MODE_CURSOR_MOVE : DRM_MODE_CURSOR_BO | DRM_MODE_CURSOR_MOVE;
    uint32_t Buffer = Wm->CursorPlaneBuffer;
    if (!KmsCursor(Flags, Kms->CursorHandles[Buffer], X, Y, Wm->CursorPlaneHotspotX, Wm->CursorPlaneHotspotY))
        return;

    Kms->CursorShown = Buffer;
    Kms->CursorStale = false;
    Wm->CursorPlaneSet = true;
    MetricsAdd(&WmMetrics.Metrics, WmMetrics.CursorMoves, 1);
    KmsRequestVblank(PresentClockNs());
}

static void
RenderCollectDamage()
{
    for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
        surface_window* Window = &Wm->Windows[i];
        window_placement* Placement = &Window->Render.Placement;
        window_placement* Shown = &Window->Render.ShownPlacement;

        bool Same = Window->Render.Placed && Window->Render.Shown && !memcmp(Placement, Shown, sizeof(window_placement));

        if (Same && Window->Render.ShownContent != Window->Content) {
            rect Damage = Placement->Visible;

            if (PlacementExact(Placement)) {
                rect Buffer = WindowDamageSince(Window, Window->Render.ShownContent);
                Buffer.X += Placement->X - (int32_t)Placement->Source[0];
                Buffer.Y += Placement->Y - (int32_t)Placement->Source[1];
                Damage = RectIntersect(Buffer, Placement->Visible);
            }

            ScreenDamageAdd(Damage);
        }

        if (!Same && Window->Render.Shown)
            ScreenDamageAdd(Shown->Visible);

        if (!Same && Window->Render.Placed)
            ScreenDamageAdd(Placement->Visible);

        Window->Render.Shown = Window->Render.Placed;
        Window->Render.ShownContent = Window->Content;
        Window->Render.ShownPlacement = Window->Render.Placed ? *Placement : window_placement{};
    }
}

static uint64_t
RenderBandCost(rect Band, uint64_t Alignment)
{
    uint64_t Cost = 0;
    uint32_t Scale = (ScreenScale(&Wm->Screen) + 119) / 120;

    for (uint32_t i = 0; i < Wm->OrderCount; ++i) {
        surface_window* Window = &Wm->Windows[Wm->Order[i]];
        rect Copy = RectIntersect(Band, Window->Render.Placement.Visible);
        if (RectEmpty(Copy) || WindowTexture(Window))
            continue;

        Cost += Alignment + (uint64_t)RhiGetTextureCopyRowPitch(CLIENT_FORMAT, Copy.Width * Scale) * Copy.Height * Scale;
    }

    return Cost;
}

static void
RenderQueueWindow(surface_window* Window, rect Area, uint8_t* Destination, uint32_t Pitch)
{
    window_placement* Placement = &Window->Render.Placement;
    uint8_t* Pixels = WindowPixels(Window);
    float* Source = Placement->Source;
    uint32_t Scale = (ScreenScale(&Wm->Screen) + 119) / 120;

    DASSERT(Wm->CopiesCount < FRAME_COPIES);
    frame_copy* Copy = &Wm->Copies[Wm->CopiesCount++];
    *Copy = frame_copy{};
    Copy->Width       = Area.Width * Scale;
    Copy->Height      = Area.Height * Scale;
    Copy->SourcePitch = Window->Stride;
    Copy->TargetPitch = Pitch;
    Copy->Target      = Destination;

    if (Scale == 1 && PlacementExact(Placement)) {
        Copy->Kind = FrameCopy_Raw;
        Copy->Source = Pixels + (uint64_t)(Area.Y - Placement->Y + (int32_t)Source[1]) * Window->Stride +
                       (uint64_t)(Area.X - Placement->X + (int32_t)Source[0]) * 4;
        return;
    }

    Copy->Source       = Pixels;
    Copy->SourceWidth  = Window->Width;
    Copy->SourceHeight = Window->Height;
    Copy->Scale        = (float)Scale;
    Copy->OffsetX      = (float)(Area.X - Placement->X);
    Copy->OffsetY      = (float)(Area.Y - Placement->Y);
    Copy->SourceX      = Source[0];
    Copy->SourceY      = Source[1];
    Copy->StepX        = Source[2] / (float)Placement->LogicalWidth;
    Copy->StepY        = Source[3] / (float)Placement->LogicalHeight;

    float Shrink = MAX(Copy->StepX, Copy->StepY) / Copy->Scale;
    Copy->Taps = (uint8_t)CLAMP(ceilf(Shrink), 2.0f, (float)SHRINK_TAPS);
    Copy->Kind = Shrink > 1 ? FrameCopy_Shrunk : FrameCopy_Scaled;
}

static uint64_t
CopyRowBytes(frame_copy* Copy)
{
    uint64_t Bytes = (uint64_t)Copy->Width * 4;

    return Copy->Kind == FrameCopy_Shrunk ? Bytes * Copy->Taps * Copy->Taps : Bytes;
}

static void
RenderCopyRow(frame_copy* Copy, uint32_t Y)
{
    uint32_t* Out = (uint32_t*)(Copy->Target + (uint64_t)Y * Copy->TargetPitch);

    switch (Copy->Kind) {
    case FrameCopy_Raw: {
        memcpy(Out, Copy->Source + (uint64_t)Y * Copy->SourcePitch, (uint64_t)Copy->Width * 4);
    } break;

    case FrameCopy_Scaled: {
        float LogicalY = Copy->OffsetY + ((float)Y + 0.5f) / Copy->Scale;
        int32_t BufferY = CLAMP((int32_t)(Copy->SourceY + LogicalY * Copy->StepY), 0, (int32_t)Copy->SourceHeight - 1);
        uint32_t* In = (uint32_t*)(Copy->Source + (uint64_t)BufferY * Copy->SourcePitch);

        for (uint32_t x = 0; x < Copy->Width; ++x) {
            float LogicalX = Copy->OffsetX + ((float)x + 0.5f) / Copy->Scale;
            int32_t BufferX = CLAMP((int32_t)(Copy->SourceX + LogicalX * Copy->StepX), 0, (int32_t)Copy->SourceWidth - 1);
            Out[x] = In[BufferX];
        }
    } break;

    case FrameCopy_Shrunk: {
        uint32_t Taps = Copy->Taps;
        uint32_t Weight = (65536 + Taps * Taps - 1) / (Taps * Taps);
        uint32_t* Rows[SHRINK_TAPS];
        for (uint32_t i = 0; i < Taps; ++i) {
            float LogicalY = Copy->OffsetY + ((float)Y + ((float)i + 0.5f) / (float)Taps) / Copy->Scale;
            int32_t BufferY = CLAMP((int32_t)(Copy->SourceY + LogicalY * Copy->StepY), 0, (int32_t)Copy->SourceHeight - 1);
            Rows[i] = (uint32_t*)(Copy->Source + (uint64_t)BufferY * Copy->SourcePitch);
        }

        double StepX = (double)Copy->StepX / ((double)Copy->Scale * Taps);
        double StartX = (double)Copy->SourceX + (double)Copy->OffsetX * (double)Copy->StepX + StepX * 0.5;
        uint64_t Step = (uint64_t)(StepX * 4294967296.0);
        uint64_t At = (uint64_t)(MAX(StartX, 0.0) * 4294967296.0);
        for (uint32_t x = 0; x < Copy->Width; ++x) {
            uint32_t Even = 0;
            uint32_t Odd = 0;
            for (uint32_t i = 0; i < Taps; ++i, At += Step) {
                uint32_t BufferX = MIN((uint32_t)(At >> 32), Copy->SourceWidth - 1);
                for (uint32_t j = 0; j < Taps; ++j) {
                    Even += Rows[j][BufferX] & 0x00FF00FFu;
                    Odd += (Rows[j][BufferX] >> 8) & 0x00FF00FFu;
                }
            }

            uint32_t Pixel = ((Even & 0xFFFF) * Weight + 0x8000) >> 16;
            Pixel |= ((Odd & 0xFFFF) * Weight + 0x8000) >> 16 << 8;
            Pixel |= ((Even >> 16) * Weight + 0x8000) >> 16 << 16;
            Pixel |= ((Odd >> 16) * Weight + 0x8000) >> 16 << 24;
            Out[x] = Pixel;
        }
    } break;
    }
}

static bool
RenderCopyPaced(uint64_t DueNs)
{
    uint64_t Left = 0;
    for (uint32_t i = Wm->CopiesDone; i < Wm->CopiesCount; ++i) {
        frame_copy* Copy = &Wm->Copies[i];
        Left += CopyRowBytes(Copy) * (Copy->Height - Copy->Row);
    }

    uint64_t Begin = GetMonoTimeNanos();
    uint64_t CursorNs = UINT64_MAX;
    bool Held = CursorHeld();
    if (Wm->CursorScheduled && !Held) {
        uint64_t Clock = PresentClockNs();
        CursorNs = Begin + (Wm->CursorAt > Clock ? Wm->CursorAt - Clock : 0);
    }

    uint64_t Total = Left;
    uint64_t Now = Begin;
    while (Wm->CopiesDone < Wm->CopiesCount) {
        frame_copy* Copy = &Wm->Copies[Wm->CopiesDone];
        if (Copy->Row == Copy->Height) {
            ++Wm->CopiesDone;
            continue;
        }

        RenderCopyRow(Copy, Copy->Row++);
        Left -= CopyRowBytes(Copy);
        Now = GetMonoTimeNanos();

        bool Early = Now + (uint64_t)((float)Left * Wm->CopyByteNs) < DueNs;
        if (Left && (Now >= CursorNs || ((Early || Held) && IoUringEventWaiting())))
            break;
    }

    if (Total > Left) {
        float ByteNs = (float)(Now - Begin) / (float)(Total - Left);
        Wm->CopyByteNs += (ByteNs - Wm->CopyByteNs) / 8;
    }

    if (Left)
        return false;

    Wm->CopiesDone = 0;
    Wm->CopiesCount = 0;

    return true;
}

static void
CloseGpuFence()
{
    if (Wm->GpuFence >= 0)
        IoUringClose(Wm->GpuFence);

    Wm->GpuFence = -1;
    Wm->GpuFenceWatched = false;
    IoUringTake(IoUringEvent_Gpu);
    ++Wm->GpuFenceTag;
}

static void
RenderCopyBand(rhi_cmdlist Cmd, rect Band, uint64_t Alignment)
{
    uint32_t Scale = (ScreenScale(&Wm->Screen) + 119) / 120;

    for (uint32_t i = 0; i < Wm->OrderCount; ++i) {
        surface_window* Window = &Wm->Windows[Wm->Order[i]];
        window_placement* Placement = &Window->Render.Placement;
        rect Copy = RectIntersect(Band, Placement->Visible);
        if (RectEmpty(Copy) || WindowTexture(Window))
            continue;

        if (Window->Render.Texture && (Window->Render.TextureWidth != (Placement->LogicalWidth * Scale) ||
                                 Window->Render.TextureHeight != (Placement->LogicalHeight * Scale))) {
            RhiDestroySampledTextureView(Window->Render.Sampled);
            RhiDestroyTexture(Window->Render.Texture);
            Window->Render.Texture = nullptr;
        }

        if (!Window->Render.Texture) {
            Window->Render.TextureWidth = (Placement->LogicalWidth * Scale);
            Window->Render.TextureHeight = (Placement->LogicalHeight * Scale);
            rhi_texture_usage Usage = (rhi_texture_usage)(TextureUsage_ShaderSampled | TextureUsage_TransferDst);
            Window->Render.Texture = RhiCreateTexture("Window", Window->Render.TextureWidth, Window->Render.TextureHeight, 1,
                                                MemoryUsage_GpuOnly, Usage, CLIENT_FORMAT);
            Window->Render.Sampled = RhiCreateSampledTextureView("Window", Window->Render.Texture, TextureFormatNone);
        }

        uint32_t Pitch = RhiGetTextureCopyRowPitch(CLIENT_FORMAT, Copy.Width * Scale);
        uint64_t Offset = ALIGN_UP(Wm->StagingUsed, Alignment);
        RenderQueueWindow(Window, Copy, Wm->StagingData + Offset, Pitch);
        RhiBufferMarkWritten(Wm->Staging, (uint32_t)Offset, Pitch * Copy.Height * Scale);
        rhi_texture_copy_region Region{0, (uint32_t)(Copy.X - Placement->X) * Scale, (uint32_t)(Copy.Y - Placement->Y) * Scale,
                                       Copy.Width * Scale, Copy.Height * Scale, (uint32_t)Offset, Pitch};
        RhiCmdUploadTextureRegions(Cmd, Window->Render.Texture, Wm->Staging, &Region, 1, TextureState_ShaderRead);
        Wm->StagingUsed = Offset + (uint64_t)Pitch * Copy.Height * Scale;
        Wm->ScreenUploaded += (uint64_t)Copy.Width * Copy.Height * 4 * Scale * Scale;
    }
}

static void
RenderUploadScreen(rhi_cmdlist Cmd)
{
    uint64_t Alignment = MaxU32(RhiGetOptimalBufferCopyOffsetAlignment(), 16u);

    while (Wm->ScreenDamageCount && Wm->CopiesCount + Wm->OrderCount <= FRAME_COPIES) {
        rect* Damage = &Wm->ScreenDamage[Wm->ScreenDamageCount - 1];
        uint64_t Room = Wm->StagingSize - Wm->StagingUsed;
        rect Band = *Damage;

        if (RenderBandCost(Band, Alignment) > Room) {
            uint32_t Fits = 0;
            uint32_t Over = Band.Height;

            while (Over - Fits > 1) {
                uint32_t Rows = Fits + (Over - Fits) / 2;
                rect Trial{Band.X, Band.Y, Band.Width, Rows};
                if (RenderBandCost(Trial, Alignment) <= Room) {
                    Fits = Rows;
                } else {
                    Over = Rows;
                }
            }

            if (!Fits)
                break;

            Band.Height = Fits;
        }

        RenderCopyBand(Cmd, Band, Alignment);

        if (Band.Height == Damage->Height) {
            --Wm->ScreenDamageCount;
            continue;
        }

        Damage->Y += (int32_t)Band.Height;
        Damage->Height -= Band.Height;
        break;
    }

}

static void
RenderDrawScreen(rhi_cmdlist Cmd, bool Overlay)
{
    rhi_rect Scissor{0, 0, Wm->Screen.Width, Wm->Screen.Height};
    RhiCmdSetScissor(Cmd, &Scissor);
    RhiCmdBindGraphicsPipeline(Cmd, Wm->WindowPipeline);

    for (uint32_t i = 0; i < Wm->OrderCount; ++i) {
        surface_window* Window = &Wm->Windows[Wm->Order[i]];
        surface_window* Root = Window;
        for (uint32_t Depth = 0; Depth < MAX_WINDOWS && WindowParent(Root); ++Depth)
            Root = WindowParent(Root);

        bool IsOverlay = Root->Kind == WindowKind_Panel && Root->Panel.Depth >= 2;
        if (IsOverlay != Overlay)
            continue;

        window_placement* Placement = &Window->Render.Placement;
        rect Visible = Placement->Visible;
        backbuffer_pool* Pool = FindBackbufferPool(Window->BackbufferPool);
        bool Imported = Pool && WindowTexture(Window);
        rhi_sampled_texture_view Sampled = Imported ? Pool->Sampled : Window->Render.Sampled;
        if (!Sampled)
            continue;

        float X = (float)(Visible.X - Placement->X);
        float Y = (float)(Visible.Y - Placement->Y);
        float Width = (float)Placement->LogicalWidth;
        float Height = (float)Placement->LogicalHeight;
        float4 UV{X / Width, Y / Height, (X + Visible.Width) / Width, (Y + Visible.Height) / Height};
        uint32_t Taps = 1;
        if (Imported) {
            float* Source = Placement->Source;
            float Shrink = MAX(Source[2] / Width, Source[3] / Height) * 120.0f / (float)ScreenScale(&Wm->Screen);
            Taps = WindowTaps(Shrink);
            UV = float4{(Source[0] + UV.x * Source[2]) / Placement->Width,
                         (Source[1] + UV.y * Source[3]) / Placement->Height,
                         (Source[0] + UV.z * Source[2]) / Placement->Width,
                         (Source[1] + UV.w * Source[3]) / Placement->Height};
        }

        window_draw Draw{};
        Draw.Dst = float4{(float)Visible.X, (float)Visible.Y, (float)Visible.Width, (float)Visible.Height};
        Draw.UV = UV;
        Draw.OutputSize = float2{(float)Wm->LogicalWidth, (float)Wm->LogicalHeight};
        Draw.TextureIndex = RhiGetSampledTextureIndex(Sampled);
        Draw.SamplerIndex = RhiGetSamplerIndex(Wm->Sampler);
        Draw.Opaque = Window->Opaque;
        Draw.Taps = Taps;

        RhiSetDrawConstant(Cmd, BYTEVIEW(&Draw));
        RhiCmdDraw(Cmd, 6, 1, 0, 0);

        Window->Render.Drawn = !ScreenDamagePending(Visible);
    }
}

static rect
RenderPhysicalRect(rect Logical)
{
    uint32_t Scale = ScreenScale(&Wm->Screen);
    int32_t X = (int32_t)floor((double)Logical.X * Scale / 120);
    int32_t Y = (int32_t)floor((double)Logical.Y * Scale / 120);
    int32_t Right = (int32_t)ceil(((double)Logical.X + Logical.Width) * Scale / 120);
    int32_t Bottom = (int32_t)ceil(((double)Logical.Y + Logical.Height) * Scale / 120);

    return RectClip(rect{X, Y, (uint32_t)MAX(Right - X, 0), (uint32_t)MAX(Bottom - Y, 0)}, Wm->Screen.Width, Wm->Screen.Height);
}

static void
RenderReadback(rhi_cmdlist Cmd, rhi_texture Screen, rhi_buffer* Buffer)
{
    if (!*Buffer) {
        uint64_t Size = RhiGetTextureCopyBufferSize(SCREEN_FORMAT, Wm->Screen.Width, Wm->Screen.Height);
        *Buffer = RhiCreateBuffer("Readback", Size, BufferUsage_CopyDst, MemoryUsage_GpuToCpu);
    }

    RhiCmdTransitionTexture(Cmd, Screen, TextureState_TransferSrc);
    RhiCmdCopyTextureToBuffer(Cmd, Screen, *Buffer, 0);
}

static void
RenderMarkPlaneCursor()
{
    cursor_plane_image* Plane = &Wm->CursorPlaneImage;
    surface_window* PlaneWindow = Wm->CursorOnPlane && Plane->Window && !Plane->Hidden ? WindowFromHandle(Plane->Window) : nullptr;
    if (PlaneWindow)
        PlaneWindow->Render.Drawn = true;
}

static void
RenderCommit()
{
    Wm->Frame = MAX(Wm->Frame + 1, 1u);

    for (uint32_t i = 0; i < Wm->WindowsCount; ++i) {
        surface_window* Window = &Wm->Windows[i];
        Window->PresentFrame = Window->Handle && Window->Render.Drawn ? Wm->Frame : 0;
        Window->PresentContent = Window->Render.ShownContent;
    }

    Wm->PendingLock = Wm->Lock.Serial;
    Wm->RenderedNs = PresentClockNs();
}

static void
RenderFrame()
{
    rhi_cmdlist Cmd = RhiFrameBegin(&Wm->Scratch);

    RenderPlaceWindows();
    RenderUpdateHits();
    RenderCollectDamage();

    Wm->FrameDamageCount = 0;
    for (uint32_t i = 0; i < Wm->ScreenDamageCount; ++i)
        FrameDamageAdd(Wm->ScreenDamage[i]);

    Wm->StagingUsed = 0;
    if (!Wm->CursorOnPlane) {
        CursorTakePosition();
        RenderUploadCursor(Cmd);
    }

    RenderCursorDamage();
    RenderUploadScreen(Cmd);
    for (uint32_t i = 0; i < Wm->OrderCount; ++i) {
        rhi_texture Texture = WindowTexture(&Wm->Windows[Wm->Order[i]]);
        if (Texture)
            RhiCmdTransitionTexture(Cmd, Texture, TextureState_ShaderRead);
    }

    RenderBuildUi();
    UiRenderUpload(&Wm->Ui, Cmd);
    BarFontUpload(Cmd);
    RenderUploadSystemLoad(Cmd);

    bool Bare = false;
    bool WithCursor = false;
    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        capture_session* Session = &Wm->CaptureSessions[i];
        if (!Session->Connection)
            continue;

        if (!Session->Tracked) {
            Session->Tracked = true;
            Session->Damage[0] = rect{0, 0, Wm->Screen.Width, Wm->Screen.Height};
            Session->DamageCount = 1;
        } else {
            for (uint32_t j = 0; j < Wm->FrameDamageCount; ++j)
                RectListAdd(Session->Damage, &Session->DamageCount, CAPTURE_DAMAGE_RECTS, RenderPhysicalRect(Wm->FrameDamage[j]));

            for (uint32_t j = 0; j < Wm->CursorDamageCount && Session->Cursor; ++j)
                RectListAdd(Session->Damage, &Session->DamageCount, CAPTURE_DAMAGE_RECTS, RenderPhysicalRect(Wm->CursorDamage[j]));
        }

        if (!Session->Pool || !Session->DamageCount)
            continue;

        Session->Pending = true;
        Session->Status = CaptureStatus_Failed;
        WithCursor = WithCursor || Session->Cursor;
        Bare = Bare || !Session->Cursor;
    }

    RhiSetClearColor(0, 0, 0);
    rhi_texture Screen = Wm->Outputs[Wm->OutputIndex];
    RhiPassBegin("Compose", &Wm->OutputViews[Wm->OutputIndex], 1, nullptr, Pass_ClearColor);
    RenderDrawScreen(Cmd, false);
    UiRenderDraw(&Wm->Ui, Cmd);
    RenderDrawSystemLoad(Cmd);
    RenderDrawScreen(Cmd, true);

    if (Bare) {
        RhiPassEnd();
        RenderReadback(Cmd, Screen, &Wm->ReadbackBare);
        RhiPassBegin("Cursor", &Wm->OutputViews[Wm->OutputIndex], 1, nullptr, (rhi_pass_flags)0);
    }

    RenderDrawCursor(Cmd);
    RhiPassEnd();

    RenderMarkPlaneCursor();

    if (WithCursor)
        RenderReadback(Cmd, Screen, &Wm->Readback);

    if (Wm->OutputExternal)
        RhiCmdTransitionTexture(Cmd, Screen, TextureState_External);

    for (uint32_t i = 0; i < Wm->OrderCount; ++i) {
        rhi_texture Texture = WindowTexture(&Wm->Windows[Wm->Order[i]]);
        if (Texture)
            RhiCmdTransitionTexture(Cmd, Texture, TextureState_External);
    }

    RenderCommit();
    Wm->RenderDirty = Wm->ScreenDamageCount != 0;
}

static backbuffer_pool*
RenderScanoutPool()
{
    layout* Layout = &Wm->Layout;
    client_stack* Stack = LayoutActiveStack(Layout);
    bool Zoomed = (Stack->Flags & STACK_FLAG_ZOOM) && Stack->ActiveClient;

    if (!Kms || !Kms->Active || !Kms->Connected || Kms->Modeset)
        return nullptr;

    if (Wm->Menu.Open || Wm->Overview.Open)
        return nullptr;

    if (!Wm->CursorOnPlane && !Pointer->CursorHidden)
        return nullptr;

    if (!Wm->Lock.Serial && (!Zoomed || LayoutBorderColor(Layout) != COLOR_NONE))
        return nullptr;

    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        if (Wm->CaptureSessions[i].Connection)
            return nullptr;
    }

    RenderPlaceWindows();
    if (!Wm->OrderCount)
        return nullptr;

    surface_window* Window = &Wm->Windows[Wm->Order[Wm->OrderCount - 1]];
    window_placement* Placement = &Window->Render.Placement;
    backbuffer_pool* Pool = WindowTexture(Window) ? FindBackbufferPool(Window->BackbufferPool) : nullptr;
    if (!Pool || (!Window->Opaque && Wm->OrderCount > 1))
        return nullptr;

    if (Placement->X || Placement->Y || Placement->Width != Wm->Screen.Width || Placement->Height != Wm->Screen.Height ||
        Placement->LogicalWidth != Wm->LogicalWidth || Placement->LogicalHeight != Wm->LogicalHeight)
        return nullptr;

    float* Source = Placement->Source;
    if (Source[0] != 0 || Source[1] != 0 || Source[2] != (float)Placement->Width || Source[3] != (float)Placement->Height)
        return nullptr;

    if (!Pool->ScanoutTried) {
        Pool->ScanoutTried = true;
        Pool->ScanoutFb = KmsCreateClientFramebuffer(Pool);
    }

    return Pool->ScanoutFb ? Pool : nullptr;
}

static bool
RenderScanout(backbuffer_pool* Pool)
{
    RenderUpdateHits();
    RenderCollectDamage();
    Wm->RenderDirty = false;

    if (!KmsPresent(Pool->ScanoutFb, Pool->Handle)) {
        LOG("nyla-wm kms: scanout of client buffer %ux%u failed, compositing it", Wm->Screen.Width, Wm->Screen.Height);
        KmsCloseClientFramebuffer(Pool->ScanoutFb, Pool->Handle);
        Pool->ScanoutFb = 0;
        Wm->RenderDirty = true;
        return false;
    }

    for (uint32_t i = 0; i < Wm->OrderCount; ++i) {
        surface_window* Window = &Wm->Windows[Wm->Order[i]];
        Window->Render.Drawn = WindowTexture(Window) || !ScreenDamagePending(Window->Render.Placement.Visible);
    }

    RenderMarkPlaneCursor();
    RenderCommit();

    return true;
}

static void
RenderQueueRects(uint8_t* Target, uint32_t Stride, uint8_t* Source, uint32_t Pitch, rect* Rects, uint32_t Count)
{
    for (uint32_t i = 0; i < Count; ++i) {
        rect Area = RectClip(Rects[i], Wm->Screen.Width, Wm->Screen.Height);
        DASSERT(Wm->CopiesCount < FRAME_COPIES);

        frame_copy* Copy = &Wm->Copies[Wm->CopiesCount++];
        *Copy = frame_copy{};
        Copy->Kind        = FrameCopy_Raw;
        Copy->Width       = Area.Width;
        Copy->Height      = Area.Width ? Area.Height : 0;
        Copy->SourcePitch = Pitch;
        Copy->TargetPitch = Stride;
        Copy->Source      = Source + (uint64_t)Area.Y * Pitch + (uint64_t)Area.X * 4;
        Copy->Target      = Target + (uint64_t)Area.Y * Stride + (uint64_t)Area.X * 4;
    }
}

static void
QueueScreenShareFrames()
{
    uint32_t Pitch = RhiGetTextureCopyRowPitch(SCREEN_FORMAT, Wm->Screen.Width);

    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        capture_session* Session = &Wm->CaptureSessions[i];
        if (!Session->Pending)
            continue;

        if (Session->Width != Wm->Screen.Width || Session->Height != Wm->Screen.Height) {
            Session->Status = CaptureStatus_Constraints;
            continue;
        }

        backbuffer_pool* Pool = Session->Pool;
        uint8_t* Target = MapBackbufferPoolWritable(Pool);
        if (!Target || (uint64_t)Session->Offset + (uint64_t)Session->Stride * Session->Height > Pool->Mapped)
            continue;

        uint8_t* Source = nullptr;
        if (Session->Cursor) {
            Wm->ReadbackData = Wm->ReadbackData ? Wm->ReadbackData : RhiMapBuffer(Wm->Readback);
            Source = Wm->ReadbackData;
        } else {
            Wm->ReadbackBareData = Wm->ReadbackBareData ? Wm->ReadbackBareData : RhiMapBuffer(Wm->ReadbackBare);
            Source = Wm->ReadbackBareData;
        }

        rect Damage[CAPTURE_DAMAGE_RECTS];
        uint32_t DamageCount = Session->DamageCount;
        memcpy(Damage, Session->Damage, sizeof(Damage));
        for (uint32_t j = 0; j < Session->BackbufferDamageCount; ++j)
            RectListAdd(Damage, &DamageCount, CAPTURE_DAMAGE_RECTS, Session->BackbufferDamage[j]);

        RenderQueueRects(Target + Session->Offset, Session->Stride, Source, Pitch, Damage, DamageCount);
        Session->Status = CaptureStatus_Ready;
    }
}

static void
FinishScreenShareFrames(bool Copied)
{
    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        capture_session* Session = &Wm->CaptureSessions[i];
        if (Session->Pending && Session->Status == CaptureStatus_Ready && (!Copied || Session->Pool->Faulted))
            Session->Status = CaptureStatus_Failed;
    }

    if (Wm->ReadbackData)
        RhiUnmapBuffer(Wm->Readback);

    if (Wm->ReadbackBareData)
        RhiUnmapBuffer(Wm->ReadbackBare);

    Wm->ReadbackData = nullptr;
    Wm->ReadbackBareData = nullptr;
}

static void
SetScreen(screen_info* Screen)
{
    screen_info Old = Wm->Screen;
    uint32_t OldWidth = Wm->LogicalWidth;
    uint32_t OldHeight = Wm->LogicalHeight;
    Wm->Screen = *Screen;
    Wm->LogicalWidth = ScreenLogicalWidth(Screen);
    Wm->LogicalHeight = ScreenLogicalHeight(Screen);
    if (!memcmp(&Old, Screen, sizeof(Old)))
        return;

    SendScreen();

    bool Resized = Screen->Width != Old.Width || Screen->Height != Old.Height;
    if (Resized || Wm->LogicalWidth != OldWidth || Wm->LogicalHeight != OldHeight) {
        if (!Pointer->Known) {
            Pointer->Known = true;
            Pointer->X = Wm->LogicalWidth / 2.0;
            Pointer->Y = Wm->LogicalHeight / 2.0;
        }

        PointerMoveTo(Pointer->X, Pointer->Y, Pointer->Time);
    }

    if (Resized)
        UpdateScreenShareConstraints();
}

static void
RenderResize(screen_info* Screen)
{
    if (Wm->Stage == FrameStage_Upload) {
        while (!RenderCopyPaced(0))
            continue;

        RhiFrameEnd(&Wm->Scratch);
    }

    if (Wm->Stage == FrameStage_Capture)
        FinishScreenShareFrames(false);

    Wm->CopiesCount = 0;
    Wm->CopiesDone = 0;
    RhiWaitCmdList(rhi->GraphicsQueue.Cmd);
    CloseGpuFence();
    if (Wm->Stage != FrameStage_None)
        FinishFrame();

    if (Kms) {
        KmsReleaseOutputs();
    } else {
        for (uint32_t i = 0; i < Wm->OutputsCount; ++i) {
            RhiDestroyRenderTargetView(Wm->OutputViews[i]);
            RhiDestroyTexture(Wm->Outputs[i]);
        }
    }

    RhiUnmapBuffer(Wm->Staging);
    RhiDestroyBuffer(Wm->Staging);

    if (Wm->Readback) {
        RhiDestroyBuffer(Wm->Readback);
        Wm->Readback = nullptr;
    }

    if (Wm->ReadbackBare) {
        RhiDestroyBuffer(Wm->ReadbackBare);
        Wm->ReadbackBare = nullptr;
    }

    SetScreen(Screen);
    LayoutSetMonitor(&Wm->Layout, rect{0, 0, Wm->LogicalWidth, Wm->LogicalHeight}, BAR_HEIGHT);
    for (uint32_t i = 0; i < Wm->WindowsCount; ++i)
        Wm->Windows[i].Render.Shown = false;

    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i)
        Wm->CaptureSessions[i].Tracked = false;

    Wm->UiShownBar = false;
    Wm->CursorDrawn = false;
    Wm->LayoutDirty = true;
    Wm->RenderDirty = true;
    RenderCreateOutput();
}
