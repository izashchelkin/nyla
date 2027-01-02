static void
RhiPassBegin(const char* Name, rhi_render_target_view* Targets, uint64_t Count, rhi_depth_stencil_view Depth,
             rhi_pass_flags Flags)
{
    rhi_cmdlist Cmd = RhiState->GraphicsQueue.Cmd;
    DASSERT(Cmd->CommandBuffer && !Cmd->Pass && Count <= RHI_MAX_RENDER_TARGETS && (Count || Depth));
    DASSERT(Cmd->PassCount < RhiState->Limits.MaxPassCount);

#ifndef NDEBUG
    id<MTLTexture> Size = Count ? Targets[0]->View : Depth->View;

    for (uint64_t i = 0; i < Count; ++i) {
        bool SameSize = Targets[i]->View.width == Size.width && Targets[i]->View.height == Size.height;
        DASSERT(SameSize);
    }

    if (Depth) {
        bool SameSize = Depth->View.width == Size.width && Depth->View.height == Size.height;
        DASSERT(SameSize);
    }
#endif

    MTLRenderPassDescriptor* Desc = [MTLRenderPassDescriptor renderPassDescriptor];

    for (uint64_t i = 0; i < Count; ++i) {
        Desc.colorAttachments[i].texture = Targets[i]->View;
        Desc.colorAttachments[i].loadAction = Flags & Pass_ClearColor ? MTLLoadActionClear : MTLLoadActionLoad;
        Desc.colorAttachments[i].storeAction = MTLStoreActionStore;
        Desc.colorAttachments[i].clearColor =
            MTLClearColorMake(RhiState->ClearColor[0], RhiState->ClearColor[1], RhiState->ClearColor[2], RhiState->ClearColor[3]);
    }

    if (Depth) {
        Desc.depthAttachment.texture = Depth->View;
        Desc.depthAttachment.loadAction = Flags & Pass_ClearDepth ? MTLLoadActionClear : MTLLoadActionLoad;
        Desc.depthAttachment.storeAction = MTLStoreActionStore;
        Desc.depthAttachment.clearDepth = 1;

        if (Depth->Texture->Format == D32_Float_S8_UINT) {
            Desc.stencilAttachment.texture = Depth->View;
            Desc.stencilAttachment.loadAction = Desc.depthAttachment.loadAction;
            Desc.stencilAttachment.storeAction = MTLStoreActionStore;
            Desc.stencilAttachment.clearStencil = 0;
        }
    }

    Cmd->Pass = [Desc retain];
#if RHI_NAMES
    Cmd->PassName = [MetalString(Name) copy];
#endif
    MetalBeginRender(Cmd);
}

static void
RhiPassEnd()
{
    rhi_cmdlist Cmd = RhiState->GraphicsQueue.Cmd;
    DASSERT(Cmd->Pass);

    MetalEndRender(Cmd);
    [Cmd->Pass release];
    Cmd->Pass = nil;
#if RHI_NAMES
    [Cmd->PassName release];
    Cmd->PassName = nil;
#endif
    Cmd->PassConstantHead += CbvOffset(RhiState->Limits.PassConstantSize);
    ++Cmd->PassCount;
}
