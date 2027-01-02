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

    DisplayCreateOutputs();

    App->ScreenDamage[0] = rect{0, 0, App->LogicalWidth, App->LogicalHeight};
    App->ScreenDamageCount = 1;

    uint64_t OutputBytes = RhiGetTextureCopyBufferSize(Format, App->Screen.Width, App->Screen.Height);

    App->StagingSize = 2 * OutputBytes;
    App->Staging = RhiCreateBuffer("Staging", App->StagingSize, BufferUsage_CopySrc, MemoryUsage_CpuToGpu);
    App->StagingData = RhiMapBuffer(App->Staging);

    App->OutputIndex = 0;
}

static void
RenderInit()
{
    rhi_texture_format Format = SCREEN_FORMAT;
    rhi_texture_usage ScreenUsage = (rhi_texture_usage)(TextureUsage_ShaderSampled | TextureUsage_TransferDst);
    RenderCreateOutput();

    App->WindowVertexShader = RhiCreateShader(Shader_Vertex, byteview{WindowVertexCode, sizeof(WindowVertexCode)});
    App->WindowPixelShader = RhiCreateShader(Shader_Pixel, byteview{WindowPixelCode, sizeof(WindowPixelCode)});
    App->WindowPipeline =
        RhiCreateGraphicsPipeline(&App->Scratch, "Window", App->WindowVertexShader, App->WindowPixelShader,
                                  nullptr, 0, nullptr, 0, &Format, 1, (rhi_pipeline_flags)0, TextureFormatNone);

    App->CursorTexture = RhiCreateTexture("Cursor", CURSOR_SIZE, CURSOR_SIZE, 1, MemoryUsage_GpuOnly, ScreenUsage, CLIENT_FORMAT);
    App->CursorView = RhiCreateSampledTextureView("Cursor", App->CursorTexture, TextureFormatNone);

    App->Sampler = RhiCreateSampler("Screen", FilterLinear, FilterLinear, AddressClampToEdge, AddressClampToEdge,
                                      AddressClampToEdge, 1);

    UiInit(&App->Ui, 8 << 10);
    UiRenderBootstrap(&App->Ui, Format, TextureFormatNone);

    App->SystemLoadVertexShader = RhiCreateShader(Shader_Vertex, byteview{SystemLoadVertexCode, sizeof(SystemLoadVertexCode)});
    App->SystemLoadPixelShader = RhiCreateShader(Shader_Pixel, byteview{SystemLoadPixelCode, sizeof(SystemLoadPixelCode)});
    rhi_vertex_binding_desc Binding{0, sizeof(system_load_sample), PerInstance};
    rhi_vertex_attribute_desc Attributes[] = {
        rhi_vertex_attribute_desc{0, "POSITION"_s, R32G32B32A32Float, offsetof(system_load_sample, A)},
        rhi_vertex_attribute_desc{0, "TEXCOORD"_s, R32G32B32A32Float, offsetof(system_load_sample, B)},
        rhi_vertex_attribute_desc{0, "NORMAL"_s, R32G32B32A32Float, offsetof(system_load_sample, C)},
        rhi_vertex_attribute_desc{0, "COLOR"_s, R32G32B32A32Float, offsetof(system_load_sample, D)},
    };
    App->SystemLoadPipeline =
        RhiCreateGraphicsPipeline(&App->Scratch, "Load", App->SystemLoadVertexShader, App->SystemLoadPixelShader, &Binding, 1,
                                  Attributes, COUNT(Attributes), &Format, 1, (rhi_pipeline_flags)0, TextureFormatNone);

    uint32_t SystemLoadBytes = SYSTEM_LOAD_HISTORY * (uint32_t)sizeof(system_load_sample);
    App->SystemLoadSamples = RhiCreateBuffer("Load", SystemLoadBytes, BufferUsage_Vertex, MemoryUsage_CpuToGpu);
    memset(RhiMapBuffer(App->SystemLoadSamples), 0, SystemLoadBytes);
    RhiUnmapBuffer(App->SystemLoadSamples);
    RhiBufferMarkWritten(App->SystemLoadSamples, 0, SystemLoadBytes);
    App->SystemLoadUploaded = UINT64_MAX;
}

static void
ScreenDamageAdd(rect Rect)
{
    RectListAdd(App->ScreenDamage, &App->ScreenDamageCount, COUNT(App->ScreenDamage),
                RectClip(Rect, App->LogicalWidth, App->LogicalHeight));
}

static bool
ScreenDamagePending(rect Rect)
{
    for (uint32_t i = 0; i < App->ScreenDamageCount; ++i) {
        if (RectsOverlap(Rect, App->ScreenDamage[i]))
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
    rect Visible = RectIntersect(Logical, RectClip(Clip, App->Screen.Width, App->Screen.Height));

    if (PlacementExact(Placement)) {
        rect Buffer{X - (int32_t)Source[0], Y - (int32_t)Source[1], Window->Width, Window->Height};
        Visible = RectIntersect(Visible, Buffer);
    }

    if (RectEmpty(Visible))
        return;

    Placement->Visible = Visible;
    Window->Render.Placed = true;
    App->Order[App->OrderCount++] = (uint16_t)(Window - App->Windows);
}

static void
RenderPlaceTree(surface_window* Window, int32_t X, int32_t Y, rect Clip)
{
    uint16_t Children[MAX_WINDOWS];
    uint32_t Count = 0;

    for (uint32_t i = 0; i < App->WindowsCount; ++i) {
        surface_window* Child = &App->Windows[i];
        if (!Child->Handle || Child->Render.Positioned || Child->Parent != Window ||
            Child->Kind != WindowKind_Child)
            continue;

        uint32_t At = Count;
        while (At > 0 && App->Windows[Children[At - 1]].SubZ > Child->SubZ) {
            Children[At] = Children[At - 1];
            --At;
        }

        Children[At] = (uint16_t)i;
        ++Count;
    }

    uint32_t Next = 0;
    for (; Next < Count && App->Windows[Children[Next]].SubZ < 0; ++Next) {
        surface_window* Child = &App->Windows[Children[Next]];
        RenderPlaceTree(Child, X + Child->SubX, Y + Child->SubY, Clip);
    }

    RenderPlaceWindow(Window, X, Y, Clip);

    for (; Next < Count; ++Next) {
        surface_window* Child = &App->Windows[Children[Next]];
        if (!Child->Render.Positioned)
            RenderPlaceTree(Child, X + Child->SubX, Y + Child->SubY, Clip);
    }
}

static void
RenderPlacePopups()
{
    rect Full{0, 0, App->LogicalWidth, App->LogicalHeight};
    for (uint32_t Pass = 0; Pass < MAX_POPUPS; ++Pass) {
        bool Progress = false;

        for (uint32_t i = 0; i < MAX_POPUPS; ++i) {
            popup* Popup = &App->Popups[i];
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

    uint32_t First = App->OrderCount;
    RenderPlaceTree(Window, -Content.X, -Content.Y, rect{0, 0, Content.Width, Content.Height});

    float Width = (float)Content.Width;
    float Height = (float)Content.Height;
    float Scale = MIN(MIN((float)Thumb.Width / Width, (float)Thumb.Height / Height), 1.0f);
    int32_t X = Thumb.X + (int32_t)(((float)Thumb.Width - Width * Scale) * 0.5f);
    int32_t Y = Thumb.Y + (int32_t)(((float)Thumb.Height - Height * Scale) * 0.5f);

    for (uint32_t i = First; i < App->OrderCount; ++i) {
        window_placement* Placement = &App->Windows[App->Order[i]].Render.Placement;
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
    App->OrderCount = 0;

    for (uint32_t i = 0; i < App->WindowsCount; ++i) {
        App->Windows[i].Render.Positioned = false;
        App->Windows[i].Render.Placed = false;
        App->Windows[i].Render.Drawn = false;
    }

    rect Screen{0, 0, App->LogicalWidth, App->LogicalHeight};
    if (App->Lock.Serial) {
        for (uint32_t i = 0; i < App->WindowsCount; ++i) {
            surface_window* Window = &App->Windows[i];
            if (Window->Handle && Window->Kind == WindowKind_Lock)
                RenderPlaceTree(Window, 0, 0, Screen);
        }

        return;
    }

    for (uint32_t Depth = 0; Depth <= 1; ++Depth) {
        for (uint32_t i = 0; i < App->WindowsCount; ++i) {
            surface_window* Window = &App->Windows[i];
            if (Window->Handle && Window->Kind == WindowKind_Panel && Window->Panel.Depth == Depth)
                RenderPlaceTree(Window, Window->SubX, Window->SubY, Screen);
        }
    }

    layout* Layout = &App->Layout;
    client_stack* Stack = LayoutActiveStack(Layout);

    if (App->Overview.Open) {
        for (uint16_t Id = 1; Id <= MAX_CLIENTS; ++Id) {
            surface_window* Window = LayoutClient(Layout, Id)->Used ? ClientFromId(Id)->Window : nullptr;
            if (Window)
                RenderPlaceThumb(Window, App->Overview.Thumbs[Id - 1]);
        }
    } else {
        for (uint32_t i = 0; i < Stack->ClientsCount; ++i) {
            uint16_t Id = Stack->Clients[i];
            if (Id > MAX_CLIENTS)
                continue;

            layout_client* Client = LayoutClient(Layout, Id);
            surface_window* Window = ClientFromId(Id)->Window;
            if (!Client->Visible || !Window)
                continue;

            rect Content = LayoutContentRect(Client);
            RenderPlaceTree(Window, Content.X - Window->Geometry.X, Content.Y - Window->Geometry.Y, Content);
        }
    }

    RenderPlacePopups();

    rect Full{0, 0, App->LogicalWidth, App->LogicalHeight};
    for (uint32_t Depth = 2; Depth <= 3; ++Depth) {
        for (uint32_t i = 0; i < App->WindowsCount; ++i) {
            surface_window* Window = &App->Windows[i];
            if (Window->Handle && Window->Kind == WindowKind_Panel && Window->Panel.Depth == Depth)
                RenderPlaceTree(Window, Window->SubX, Window->SubY, Full);
        }
    }

    RenderPlacePopups();
}

static void
RenderUpdateHits()
{
    bool Changed = App->HitsCount != App->OrderCount;

    for (uint32_t i = 0; i < App->OrderCount; ++i) {
        surface_window* Window = &App->Windows[App->Order[i]];
        window_placement* Placement = &Window->Render.Placement;
        window_hit Hit{Window->Handle, Placement->X, Placement->Y, Placement->Visible};

        if (memcmp(&App->Hits[i], &Hit, sizeof(Hit))) {
            App->Hits[i] = Hit;
            Changed = true;
        }
    }

    App->HitsCount = App->OrderCount;
    App->Pointer.Dirty = App->Pointer.Dirty || Changed;
}

static void
RenderUploadCursor(rhi_cmdlist Cmd)
{
    surface_window* Window = App->Pointer.CursorWindow ? WindowFromHandle(App->Pointer.CursorWindow) : nullptr;
    uint8_t* Pixels = Window && Window->Mapped ? WindowPixels(Window) : nullptr;
    uint32_t Shown = Pixels ? App->Pointer.CursorWindow : 0;
    cursor_picture* Picture = &CursorPictures[App->Pointer.CursorPicture];
    uint32_t Content = Pixels ? Window->Content : App->Pointer.CursorPicture;

    if (App->CursorReady && Shown == App->CursorShown && Content == App->CursorShownContent)
        return;

    uint32_t Width = Pixels ? MIN(Window->Width, (uint32_t)CURSOR_SIZE) : CursorPictureWidth(Picture);
    uint32_t Height = Pixels ? MIN(Window->Height, (uint32_t)CURSOR_SIZE) : CursorPictureHeight(Picture);
    uint32_t PaddedWidth = MIN(Width + 1, (uint32_t)CURSOR_SIZE);
    uint32_t PaddedHeight = MIN(Height + 1, (uint32_t)CURSOR_SIZE);
    uint32_t Pitch = RhiGetTextureCopyRowPitch(CLIENT_FORMAT, PaddedWidth);

    for (uint32_t y = 0; y < PaddedHeight; ++y) {
        uint32_t* Out = (uint32_t*)(App->StagingData + (uint64_t)y * Pitch);
        uint32_t SourceY = MIN(y, Height - 1);

        for (uint32_t x = 0; x < PaddedWidth; ++x) {
            uint32_t SourceX = MIN(x, Width - 1);
            if (Pixels) {
                uint32_t Pixel = ((uint32_t*)(Pixels + (uint64_t)SourceY * Window->Stride))[SourceX];
                Out[x] = Window->Opaque ? Pixel | 0xFF000000u : Pixel;
            } else {
                Out[x] = CursorPicturePixel(Picture, SourceX, SourceY);
            }
        }
    }

    RhiBufferMarkWritten(App->Staging, 0, Pitch * PaddedHeight);

    rhi_texture_copy_region Region{0, 0, 0, PaddedWidth, PaddedHeight, 0, Pitch};
    RhiCmdUploadTextureRegions(Cmd, App->CursorTexture, App->Staging, &Region, 1, TextureState_ShaderRead);

    App->StagingUsed = (uint64_t)Pitch * PaddedHeight;
    App->CursorReady = true;
    App->CursorShown = Shown;
    App->CursorShownContent = Content;
    App->CursorWidth = Width;
    App->CursorHeight = Height;
}

static rect
RenderCursorRect()
{
    if (App->CursorOnPlane || App->Pointer.CursorHidden || !App->CursorReady)
        return rect{};

    int32_t HotspotX = App->CursorShown ? App->Pointer.HotspotX : CursorPictures[App->CursorShownContent].HotspotX;
    int32_t HotspotY = App->CursorShown ? App->Pointer.HotspotY : CursorPictures[App->CursorShownContent].HotspotY;

    surface_window* Window = App->CursorShown ? WindowFromHandle(App->CursorShown) : nullptr;
    uint32_t Scale = Window ? (uint32_t)MAX(Window->Scale, 1) : 1;

    return rect{App->CursorX - HotspotX, App->CursorY - HotspotY, App->CursorWidth / Scale, App->CursorHeight / Scale};
}

static void
RenderCursorDamage()
{
    rect Rect = RenderCursorRect();
    bool Drawn = !RectEmpty(Rect);
    App->CursorDamageCount = 0;

    if (Drawn == App->CursorDrawn && !memcmp(&Rect, &App->CursorDrawnRect, sizeof(rect)) &&
        App->CursorShown == App->CursorDrawnWindow && App->CursorShownContent == App->CursorDrawnContent)
        return;

    rect Size{0, 0, App->LogicalWidth, App->LogicalHeight};
    RectListAdd(App->CursorDamage, &App->CursorDamageCount, COUNT(App->CursorDamage),
                RectIntersect(App->CursorDrawnRect, Size));
    RectListAdd(App->CursorDamage, &App->CursorDamageCount, COUNT(App->CursorDamage), RectIntersect(Rect, Size));

    App->CursorDrawn = Drawn;
    App->CursorDrawnRect = Rect;
    App->CursorDrawnWindow = App->CursorShown;
    App->CursorDrawnContent = App->CursorShownContent;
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
    Draw.UV = float4{0, 0, (float)App->CursorWidth / CURSOR_SIZE, (float)App->CursorHeight / CURSOR_SIZE};
    Draw.OutputSize = float2{(float)App->LogicalWidth, (float)App->LogicalHeight};
    Draw.TextureIndex = RhiGetSampledTextureIndex(App->CursorView);
    Draw.SamplerIndex = RhiGetSamplerIndex(App->Sampler);
    Draw.Taps = WindowTaps((float)App->CursorWidth / (float)Rect.Width * 120.0f / (float)ScreenScale(&App->Screen));

    rhi_rect Scissor{0, 0, App->Screen.Width, App->Screen.Height};
    RhiCmdSetScissor(Cmd, &Scissor);
    RhiCmdBindGraphicsPipeline(Cmd, App->WindowPipeline);
    RhiSetDrawConstant(Cmd, BYTEVIEW(&Draw));
    RhiCmdDraw(Cmd, 6, 1, 0, 0);

    surface_window* Window = App->CursorShown ? WindowFromHandle(App->CursorShown) : nullptr;
    if (Window)
        Window->Render.Drawn = true;
}

static void
RenderStaleAll(surface_window* Window)
{
    window_render* Render = &Window->Render;
    window_placement* Placement = &Render->Placement;

    Render->TextureScale   = (ScreenScale(&App->Screen) + 119) / 120;
    Render->TextureContent = Window->Content;
    memcpy(Render->TextureSource, Placement->Source, sizeof(Render->TextureSource));

    Render->Stale[0] = rect{0, 0, Placement->LogicalWidth, Placement->LogicalHeight};
    Render->StaleCount = 1;
}

static bool
RenderTextureFits(surface_window* Window)
{
    window_render* Render = &Window->Render;
    uint32_t Scale = (ScreenScale(&App->Screen) + 119) / 120;

    return Render->Texture && Render->TextureWidth == Render->Placement.LogicalWidth * Scale &&
           Render->TextureHeight == Render->Placement.LogicalHeight * Scale;
}

static void
RenderCollectStale(surface_window* Window)
{
    window_render* Render = &Window->Render;
    window_placement* Placement = &Render->Placement;
    if (!Render->Placed || !RenderTextureFits(Window) || WindowTexture(Window))
        return;

    if (Render->TextureScale != (ScreenScale(&App->Screen) + 119) / 120 ||
        memcmp(Render->TextureSource, Placement->Source, sizeof(Render->TextureSource)) != 0) {
        RenderStaleAll(Window);
        return;
    }

    if (Render->TextureContent == Window->Content)
        return;

    if (!PlacementExact(Placement)) {
        RenderStaleAll(Window);
        return;
    }

    rect Damage = WindowDamageSince(Window, Render->TextureContent);
    Damage.X -= (int32_t)Placement->Source[0];
    Damage.Y -= (int32_t)Placement->Source[1];
    RectListAdd(Render->Stale, &Render->StaleCount, STALE_RECTS,
                RectClip(Damage, Placement->LogicalWidth, Placement->LogicalHeight));
    Render->TextureContent = Window->Content;
}

static void
RenderStaleRemove(window_render* Render, rect Copied)
{
    rect Stale[STALE_RECTS];
    uint32_t StaleCount = Render->StaleCount;
    memcpy(Stale, Render->Stale, sizeof(Stale));
    Render->StaleCount = 0;

    for (uint32_t i = 0; i < StaleCount; ++i) {
        rect Old = Stale[i];
        rect Cut = RectIntersect(Old, Copied);
        if (RectEmpty(Cut)) {
            RectListAdd(Render->Stale, &Render->StaleCount, STALE_RECTS, Old);
            continue;
        }

        uint32_t Left = (uint32_t)(Cut.X - Old.X);
        uint32_t Top = (uint32_t)(Cut.Y - Old.Y);
        rect Parts[] = {
            rect{Old.X, Old.Y, Old.Width, Top},
            rect{Old.X, Cut.Y + (int32_t)Cut.Height, Old.Width, Old.Height - Top - Cut.Height},
            rect{Old.X, Cut.Y, Left, Cut.Height},
            rect{Cut.X + (int32_t)Cut.Width, Cut.Y, Old.Width - Left - Cut.Width, Cut.Height},
        };
        for (uint32_t j = 0; j < COUNT(Parts); ++j)
            RectListAdd(Render->Stale, &Render->StaleCount, STALE_RECTS, Parts[j]);
    }
}

static rect
RenderCopyArea(surface_window* Window, rect Band)
{
    window_render* Render = &Window->Render;
    window_placement* Placement = &Render->Placement;
    rect Area = RectIntersect(Band, Placement->Visible);
    if (RectEmpty(Area) || WindowTexture(Window))
        return rect{};

    if (!RenderTextureFits(Window))
        return Area;

    rect Copy{};
    for (uint32_t i = 0; i < Render->StaleCount; ++i) {
        rect Stale = Render->Stale[i];
        Stale.X += Placement->X;
        Stale.Y += Placement->Y;
        Copy = RectUnion(Copy, RectIntersect(Area, Stale));
    }

    return Copy;
}

static void
RenderCollectDamage()
{
    for (uint32_t i = 0; i < App->WindowsCount; ++i) {
        surface_window* Window = &App->Windows[i];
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

        RenderCollectStale(Window);

        Window->Render.Shown = Window->Render.Placed;
        Window->Render.ShownContent = Window->Content;
        Window->Render.ShownPlacement = Window->Render.Placed ? *Placement : window_placement{};
    }
}

static uint64_t
RenderBandCost(rect Band, uint64_t Alignment)
{
    uint64_t Cost = 0;
    uint32_t Scale = (ScreenScale(&App->Screen) + 119) / 120;

    for (uint32_t i = 0; i < App->OrderCount; ++i) {
        surface_window* Window = &App->Windows[App->Order[i]];
        rect Copy = RenderCopyArea(Window, Band);
        if (RectEmpty(Copy))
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
    uint32_t Scale = (ScreenScale(&App->Screen) + 119) / 120;

    DASSERT(App->CopiesCount < FRAME_COPIES);
    frame_copy* Copy = &App->Copies[App->CopiesCount++];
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

static void
CloseGpuFence()
{
    if (App->GpuFence >= 0)
        IoUringClose(App->GpuFence);

    App->GpuFence = -1;
    App->GpuFenceWatched = false;
    IoUringTake(IoUringEvent_Gpu);
    ++App->GpuFenceTag;
}

static void
RenderFreeTexture(window_render* Render)
{
    RhiDestroySampledTextureView(Render->Sampled);
    RhiDestroyTexture(Render->Texture);
    Render->Sampled = nullptr;
    Render->Texture = nullptr;
}

static void
RenderCopyBand(rhi_cmdlist Cmd, rect Band, uint64_t Alignment)
{
    uint32_t Scale = (ScreenScale(&App->Screen) + 119) / 120;

    for (uint32_t i = 0; i < App->OrderCount; ++i) {
        surface_window* Window = &App->Windows[App->Order[i]];
        window_placement* Placement = &Window->Render.Placement;
        rect Copy = RenderCopyArea(Window, Band);
        if (RectEmpty(Copy))
            continue;

        if (Window->Render.Texture && !RenderTextureFits(Window))
            RenderFreeTexture(&Window->Render);

        if (!Window->Render.Texture) {
            Window->Render.TextureWidth = (Placement->LogicalWidth * Scale);
            Window->Render.TextureHeight = (Placement->LogicalHeight * Scale);
            rhi_texture_usage Usage = (rhi_texture_usage)(TextureUsage_ShaderSampled | TextureUsage_TransferDst);
            Window->Render.Texture = RhiCreateTexture("Window", Window->Render.TextureWidth, Window->Render.TextureHeight, 1,
                                                MemoryUsage_GpuOnly, Usage, CLIENT_FORMAT);
            Window->Render.Sampled = RhiCreateSampledTextureView("Window", Window->Render.Texture, TextureFormatNone);
            RenderStaleAll(Window);
        }

        uint32_t Pitch = RhiGetTextureCopyRowPitch(CLIENT_FORMAT, Copy.Width * Scale);
        uint64_t Offset = ALIGN_UP(App->StagingUsed, Alignment);
        RenderQueueWindow(Window, Copy, App->StagingData + Offset, Pitch);
        RhiBufferMarkWritten(App->Staging, (uint32_t)Offset, Pitch * Copy.Height * Scale);
        rhi_texture_copy_region Region{0, (uint32_t)(Copy.X - Placement->X) * Scale, (uint32_t)(Copy.Y - Placement->Y) * Scale,
                                       Copy.Width * Scale, Copy.Height * Scale, (uint32_t)Offset, Pitch};
        RhiCmdUploadTextureRegions(Cmd, Window->Render.Texture, App->Staging, &Region, 1, TextureState_ShaderRead);
        RenderStaleRemove(&Window->Render, rect{Copy.X - Placement->X, Copy.Y - Placement->Y, Copy.Width, Copy.Height});
        App->StagingUsed = Offset + (uint64_t)Pitch * Copy.Height * Scale;
        App->ScreenUploaded += (uint64_t)Copy.Width * Copy.Height * 4 * Scale * Scale;
    }
}

static void
RenderUploadScreen(rhi_cmdlist Cmd)
{
    uint64_t Alignment = MaxU32(RhiGetOptimalBufferCopyOffsetAlignment(), 16u);

    while (App->ScreenDamageCount && App->CopiesCount + App->OrderCount <= FRAME_COPIES) {
        rect* Damage = &App->ScreenDamage[App->ScreenDamageCount - 1];
        uint64_t Room = App->StagingSize - App->StagingUsed;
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
            --App->ScreenDamageCount;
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
    rhi_rect Scissor{0, 0, App->Screen.Width, App->Screen.Height};
    RhiCmdSetScissor(Cmd, &Scissor);
    RhiCmdBindGraphicsPipeline(Cmd, App->WindowPipeline);

    for (uint32_t i = 0; i < App->OrderCount; ++i) {
        surface_window* Window = &App->Windows[App->Order[i]];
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
            float Shrink = MAX(Source[2] / Width, Source[3] / Height) * 120.0f / (float)ScreenScale(&App->Screen);
            Taps = WindowTaps(Shrink);
            UV = float4{(Source[0] + UV.x * Source[2]) / Placement->Width,
                         (Source[1] + UV.y * Source[3]) / Placement->Height,
                         (Source[0] + UV.z * Source[2]) / Placement->Width,
                         (Source[1] + UV.w * Source[3]) / Placement->Height};
        }

        window_draw Draw{};
        Draw.Dst = float4{(float)Visible.X, (float)Visible.Y, (float)Visible.Width, (float)Visible.Height};
        Draw.UV = UV;
        Draw.OutputSize = float2{(float)App->LogicalWidth, (float)App->LogicalHeight};
        Draw.TextureIndex = RhiGetSampledTextureIndex(Sampled);
        Draw.SamplerIndex = RhiGetSamplerIndex(App->Sampler);
        Draw.Opaque = Window->Opaque;
        Draw.Taps = Taps;

        RhiSetDrawConstant(Cmd, BYTEVIEW(&Draw));
        RhiCmdDraw(Cmd, 6, 1, 0, 0);

        Window->Render.Drawn = !ScreenDamagePending(Visible);
    }
}

static void
RenderReadback(rhi_cmdlist Cmd, rhi_texture Screen, rhi_buffer* Buffer)
{
    if (!*Buffer) {
        uint64_t Size = RhiGetTextureCopyBufferSize(SCREEN_FORMAT, App->Screen.Width, App->Screen.Height);
        *Buffer = RhiCreateBuffer("Readback", Size, BufferUsage_CopyDst, MemoryUsage_GpuToCpu);
    }

    RhiCmdTransitionTexture(Cmd, Screen, TextureState_TransferSrc);
    RhiCmdCopyTextureToBuffer(Cmd, Screen, *Buffer, 0);
}

static void
RenderMarkPlaneCursor()
{
    cursor_plane_image* Plane = &App->CursorPlaneImage;
    surface_window* PlaneWindow = App->CursorOnPlane && Plane->Window && !Plane->Hidden ? WindowFromHandle(Plane->Window) : nullptr;
    if (PlaneWindow)
        PlaneWindow->Render.Drawn = true;
}

static void
RenderCommit()
{
    App->Frame = MAX(App->Frame + 1, 1u);
    App->RenderedNs = PresentClockNs();

    for (uint32_t i = 0; i < App->WindowsCount; ++i) {
        surface_window* Window = &App->Windows[i];
        Window->PresentFrame = Window->Handle && Window->Render.Drawn ? App->Frame : 0;
        Window->PresentContent = Window->Render.ShownContent;

        if (Window->PresentFrame && Window->FrameCount) {
            SendFrameDone(Window, (uint32_t)(App->RenderedNs / 1000000));
            WaylandFlush(Window->Connection);
        }
    }

    App->PendingLock = App->Lock.Serial;
    IoUringFlush();
}

static void
RenderFrame()
{
    rhi_cmdlist Cmd = RhiFrameBegin(&App->Scratch);

    RenderPlaceWindows();
    RenderUpdateHits();
    RenderCollectDamage();

    App->FrameDamageCount = 0;
    for (uint32_t i = 0; i < App->ScreenDamageCount; ++i)
        FrameDamageAdd(App->ScreenDamage[i]);

    App->StagingUsed = 0;
    if (!App->CursorOnPlane) {
        CursorTakePosition();
        RenderUploadCursor(Cmd);
    }

    RenderCursorDamage();
    RenderUploadScreen(Cmd);
    for (uint32_t i = 0; i < App->OrderCount; ++i) {
        rhi_texture Texture = WindowTexture(&App->Windows[App->Order[i]]);
        if (Texture)
            RhiCmdTransitionTexture(Cmd, Texture, TextureState_ShaderRead);
    }

    RenderBuildUi();
    UiRenderUpload(&App->Ui, Cmd);
    BarFontUpload(Cmd);
    RenderUploadSystemLoad(Cmd);

    bool Bare = false;
    bool WithCursor = false;
    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        capture_session* Session = &App->CaptureSessions[i];
        if (!Session->Connection)
            continue;

        if (!Session->Tracked) {
            Session->Tracked = true;
            Session->Damage[0] = rect{0, 0, App->Screen.Width, App->Screen.Height};
            Session->DamageCount = 1;
        } else {
            for (uint32_t j = 0; j < App->FrameDamageCount; ++j)
                RectListAdd(Session->Damage, &Session->DamageCount, CAPTURE_DAMAGE_RECTS, RenderPhysicalRect(App->FrameDamage[j]));

            for (uint32_t j = 0; j < App->CursorDamageCount && Session->Cursor; ++j)
                RectListAdd(Session->Damage, &Session->DamageCount, CAPTURE_DAMAGE_RECTS, RenderPhysicalRect(App->CursorDamage[j]));
        }

        if (!Session->Pool || !Session->DamageCount)
            continue;

        Session->Pending = true;
        Session->Status = CaptureStatus_Failed;
        WithCursor = WithCursor || Session->Cursor;
        Bare = Bare || !Session->Cursor;
    }

    RhiSetClearColor(0, 0, 0);
    rhi_texture Screen = App->Outputs[App->OutputIndex];
    RhiPassBegin("Compose", &App->OutputViews[App->OutputIndex], 1, nullptr, Pass_ClearColor);
    RenderDrawScreen(Cmd, false);
    UiRenderDraw(&App->Ui, Cmd);
    RenderDrawSystemLoad(Cmd);
    RenderDrawScreen(Cmd, true);

    if (Bare) {
        RhiPassEnd();
        RenderReadback(Cmd, Screen, &App->ReadbackBare);
        RhiPassBegin("Cursor", &App->OutputViews[App->OutputIndex], 1, nullptr, (rhi_pass_flags)0);
    }

    RenderDrawCursor(Cmd);
    RhiPassEnd();

    RenderMarkPlaneCursor();

    if (WithCursor)
        RenderReadback(Cmd, Screen, &App->Readback);

    DisplayRecordFrame(Cmd, Screen);

    for (uint32_t i = 0; i < App->OrderCount; ++i) {
        rhi_texture Texture = WindowTexture(&App->Windows[App->Order[i]]);
        if (Texture)
            RhiCmdTransitionTexture(Cmd, Texture, TextureState_External);
    }

    RenderCommit();
    App->RenderDirty = App->ScreenDamageCount != 0;
}

static backbuffer_pool*
RenderScanoutPool()
{
    layout* Layout = &App->Layout;
    client_stack* Stack = LayoutActiveStack(Layout);
    bool Zoomed = (Stack->Flags & STACK_FLAG_ZOOM) && Stack->ActiveClient;

    if (!DisplayCanScanout())
        return nullptr;

    if (App->Menu.Open || App->Overview.Open)
        return nullptr;

    if (!App->CursorOnPlane && !App->Pointer.CursorHidden)
        return nullptr;

    if (!App->Lock.Serial && (!Zoomed || LayoutBorderColor(Layout) != COLOR_NONE))
        return nullptr;

    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        if (App->CaptureSessions[i].Connection)
            return nullptr;
    }

    RenderPlaceWindows();
    if (!App->OrderCount)
        return nullptr;

    surface_window* Window = &App->Windows[App->Order[App->OrderCount - 1]];
    window_placement* Placement = &Window->Render.Placement;
    backbuffer_pool* Pool = WindowTexture(Window) ? FindBackbufferPool(Window->BackbufferPool) : nullptr;
    if (!Pool || (!Window->Opaque && App->OrderCount > 1))
        return nullptr;

    if (Placement->X || Placement->Y || Placement->Width != App->Screen.Width || Placement->Height != App->Screen.Height ||
        Placement->LogicalWidth != App->LogicalWidth || Placement->LogicalHeight != App->LogicalHeight)
        return nullptr;

    float* Source = Placement->Source;
    if (Source[0] != 0 || Source[1] != 0 || Source[2] != (float)Placement->Width || Source[3] != (float)Placement->Height)
        return nullptr;

    if (!Pool->ScanoutTried) {
        Pool->ScanoutTried = true;
        Pool->ScanoutFb = DisplayCreateFramebuffer(Pool);
    }

    return Pool->ScanoutFb ? Pool : nullptr;
}

static bool
RenderScanout(backbuffer_pool* Pool)
{
    RenderUpdateHits();
    RenderCollectDamage();
    App->RenderDirty = false;

    if (!DisplayScanout(Pool)) {
        LOG("nyla-wm: scanout of client buffer %ux%u failed, compositing it", App->Screen.Width, App->Screen.Height);
        DisplayFreeFramebuffer(Pool);
        App->RenderDirty = true;
        return false;
    }

    for (uint32_t i = 0; i < App->OrderCount; ++i) {
        surface_window* Window = &App->Windows[App->Order[i]];
        Window->Render.Drawn = WindowTexture(Window) || !ScreenDamagePending(Window->Render.Placement.Visible);
    }

    RenderMarkPlaneCursor();
    RenderCommit();

    return true;
}

static void
QueueScreenShareFrames()
{
    uint32_t Pitch = RhiGetTextureCopyRowPitch(SCREEN_FORMAT, App->Screen.Width);

    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i) {
        capture_session* Session = &App->CaptureSessions[i];
        if (!Session->Pending)
            continue;

        if (Session->Width != App->Screen.Width || Session->Height != App->Screen.Height) {
            Session->Status = CaptureStatus_Constraints;
            continue;
        }

        backbuffer_pool* Pool = Session->Pool;
        uint8_t* Target = MapBackbufferPoolWritable(Pool);
        if (!Target || (uint64_t)Session->Offset + (uint64_t)Session->Stride * Session->Height > Pool->Mapped)
            continue;

        uint8_t* Source = nullptr;
        if (Session->Cursor) {
            App->ReadbackData = App->ReadbackData ? App->ReadbackData : RhiMapBuffer(App->Readback);
            Source = App->ReadbackData;
        } else {
            App->ReadbackBareData = App->ReadbackBareData ? App->ReadbackBareData : RhiMapBuffer(App->ReadbackBare);
            Source = App->ReadbackBareData;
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
        capture_session* Session = &App->CaptureSessions[i];
        if (Session->Pending && Session->Status == CaptureStatus_Ready && (!Copied || Session->Pool->Faulted))
            Session->Status = CaptureStatus_Failed;
    }

    if (App->ReadbackData)
        RhiUnmapBuffer(App->Readback);

    if (App->ReadbackBareData)
        RhiUnmapBuffer(App->ReadbackBare);

    App->ReadbackData = nullptr;
    App->ReadbackBareData = nullptr;
}

static void
SetScreen(screen_info* Screen)
{
    screen_info Old = App->Screen;
    uint32_t OldWidth = App->LogicalWidth;
    uint32_t OldHeight = App->LogicalHeight;
    App->Screen = *Screen;
    App->LogicalWidth = ScreenLogicalWidth(Screen);
    App->LogicalHeight = ScreenLogicalHeight(Screen);
    if (!memcmp(&Old, Screen, sizeof(Old)))
        return;

    SendScreen();

    bool Resized = Screen->Width != Old.Width || Screen->Height != Old.Height;
    if (Resized || App->LogicalWidth != OldWidth || App->LogicalHeight != OldHeight) {
        if (!App->Pointer.Known) {
            App->Pointer.Known = true;
            App->Pointer.X = App->LogicalWidth / 2.0;
            App->Pointer.Y = App->LogicalHeight / 2.0;
        }

        PointerMoveTo(App->Pointer.X, App->Pointer.Y, App->Pointer.Time);
    }

    if (Resized)
        UpdateScreenShareConstraints();
}

static void
RenderResize(screen_info* Screen)
{
    if (App->Stage == FrameStage_Upload) {
        while (!RenderCopyPaced(0))
            continue;

        RhiFrameEnd(&App->Scratch);
        FrameClockSubmitted();
    }

    if (App->Stage == FrameStage_Capture)
        FinishScreenShareFrames(false);

    App->CopiesCount = 0;
    App->CopiesDone = 0;
    RhiWaitCmdList(RhiState->GraphicsQueue.Cmd);
    CloseGpuFence();
    if (App->Stage != FrameStage_None)
        FinishFrame();

    DisplayReleaseOutputs();

    RhiUnmapBuffer(App->Staging);
    RhiDestroyBuffer(App->Staging);

    if (App->Readback) {
        RhiDestroyBuffer(App->Readback);
        App->Readback = nullptr;
    }

    if (App->ReadbackBare) {
        RhiDestroyBuffer(App->ReadbackBare);
        App->ReadbackBare = nullptr;
    }

    SetScreen(Screen);
    LayoutSetMonitor(&App->Layout, rect{0, 0, App->LogicalWidth, App->LogicalHeight}, BAR_HEIGHT);
    for (uint32_t i = 0; i < App->WindowsCount; ++i)
        App->Windows[i].Render.Shown = false;

    for (uint32_t i = 0; i < MAX_CAPTURE_SESSIONS; ++i)
        App->CaptureSessions[i].Tracked = false;

    App->UiShownBar.Shown = false;
    App->CursorDrawn = false;
    App->LayoutDirty = true;
    App->RenderDirty = true;
    RenderCreateOutput();
}
