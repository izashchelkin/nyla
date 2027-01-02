static void
RhiPassBegin(const char* Name, rhi_render_target_view* Rtvs, uint64_t RtvsCount, rhi_depth_stencil_view Dsv,
             rhi_pass_flags Flags)
{
    rhi_cmdlist_data* Cmd = RhiState->GraphicsQueue.Cmd;
    VkCommandBuffer Cmdbuf = Cmd->Cmdbuf;
    DASSERT(!Cmd->InPass, "render pass already active");

    RhiCmdBeginMarker(RhiState->GraphicsQueue.Cmd, Name);

    DASSERT(RtvsCount <= RHI_MAX_RENDER_TARGETS);

    VkRenderingAttachmentInfo ColorAttachmentInfos[RHI_MAX_RENDER_TARGETS]{};
    rhi_texture_data* RenderTarget = nullptr;

    for (uint64_t i = 0; i < RtvsCount; ++i) {
        rhi_texture_view_data* RenderTargetView = Rtvs[i];
        rhi_texture_data* ColorTarget = RenderTargetView->Texture;
        RhiCmdTransitionTexture(Cmd, ColorTarget, TextureState_ColorTarget);

        if (i == 0)
            RenderTarget = ColorTarget;

        ColorAttachmentInfos[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        ColorAttachmentInfos[i].imageView = RenderTargetView->ImageView;
        ColorAttachmentInfos[i].imageLayout = ColorTarget->Layout;
        ColorAttachmentInfos[i].loadOp =
            (Flags & Pass_ClearColor) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;

        ColorAttachmentInfos[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;

        for (uint32_t c = 0; c < 4; ++c)
            ColorAttachmentInfos[i].clearValue.color.float32[c] = RhiState->ClearColor[c];
    }

    VkRenderingInfo RenderingInfo{};
    RenderingInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    RenderingInfo.layerCount = 1;
    RenderingInfo.colorAttachmentCount = (uint32_t)RtvsCount;
    RenderingInfo.pColorAttachments = RtvsCount ? ColorAttachmentInfos : nullptr;

    VkRenderingAttachmentInfo DepthAttachmentInfo{};

    if (Dsv) {
        rhi_texture_data* DepthStencil = Dsv->Texture;
        RhiCmdTransitionTexture(Cmd, DepthStencil, TextureState_DepthTarget);

        if (!RenderTarget)
            RenderTarget = DepthStencil;

        DepthAttachmentInfo.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        DepthAttachmentInfo.imageView = Dsv->ImageView;
        DepthAttachmentInfo.imageLayout = DepthStencil->Layout;
        DepthAttachmentInfo.loadOp =
            (Flags & Pass_ClearDepth) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;

        DepthAttachmentInfo.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        DepthAttachmentInfo.clearValue.depthStencil.depth = 1.0f;

        RenderingInfo.pDepthAttachment = &DepthAttachmentInfo;
    }

    DASSERT(RenderTarget);

    RenderingInfo.renderArea =
        VkRect2D{VkOffset2D{0, 0}, VkExtent2D{RenderTarget->Extent.width, RenderTarget->Extent.height}};

    vkCmdBeginRendering(Cmdbuf, &RenderingInfo);
    Cmd->InPass = true;

    VkViewport Viewport{};
    Viewport.x = 0.f;
    Viewport.y = (float)RenderTarget->Extent.height;
    Viewport.width = (float)RenderTarget->Extent.width;
    Viewport.height = -(float)RenderTarget->Extent.height;
    Viewport.minDepth = 0.0f;
    Viewport.maxDepth = 1.0f;

    vkCmdSetViewport(Cmdbuf, 0, 1, &Viewport);

    VkRect2D Scissor{};
    Scissor.offset = VkOffset2D{0, 0};
    Scissor.extent = VkExtent2D{RenderTarget->Extent.width, RenderTarget->Extent.height};

    vkCmdSetScissor(Cmdbuf, 0, 1, &Scissor);
}

static void
RhiCmdSetScissor(rhi_cmdlist Cmd, rhi_rect* Rect)
{
    DASSERT(Cmd->InPass);

    VkRect2D Scissor{VkOffset2D{(int32_t)Rect->X, (int32_t)Rect->Y}, VkExtent2D{Rect->Width, Rect->Height}};
    vkCmdSetScissor(Cmd->Cmdbuf, 0, 1, &Scissor);
}

static void
RhiCmdClearRect(rhi_cmdlist Cmd, rhi_rect* Rect)
{
    DASSERT(Cmd->InPass);

    VkClearAttachment Attachment{};
    Attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    Attachment.colorAttachment = 0;
    for (uint32_t c = 0; c < 4; ++c)
        Attachment.clearValue.color.float32[c] = RhiState->ClearColor[c];

    VkClearRect Clear{VkRect2D{VkOffset2D{(int32_t)Rect->X, (int32_t)Rect->Y}, VkExtent2D{Rect->Width, Rect->Height}}, 0, 1};
    vkCmdClearAttachments(Cmd->Cmdbuf, 1, &Attachment, 1, &Clear);
}

static void
RhiPassEnd()
{
    rhi_cmdlist_data* Cmd = RhiState->GraphicsQueue.Cmd;
    VkCommandBuffer Cmdbuf = Cmd->Cmdbuf;

    DASSERT(Cmd->InPass, "no active render pass");

    vkCmdEndRendering(Cmdbuf);
    Cmd->InPass = false;
    Cmd->PassConstantHead += CbvOffset(RhiState->Limits.PassConstantSize);

    RhiCmdEndMarker(RhiState->GraphicsQueue.Cmd);
}
