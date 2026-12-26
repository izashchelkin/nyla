static rhi_state* rhi;

static NSString*
MetalString(const char* Text)
{
    return Text ? [NSString stringWithUTF8String:Text] : nil;
}

static void
MetalCheck(id Object, NSError* Error)
{
    ASSERT_ALWAYS(Object, "Metal: %s", Error ? [[Error localizedDescription] UTF8String] : "resource creation failed");
}

static MTLPixelFormat
MetalTextureFormat(rhi_texture_format Format)
{
    switch (Format) {
    case R8_UNORM: {
        return MTLPixelFormatR8Unorm;
    } break;

    case R16_Float: {
        return MTLPixelFormatR16Float;
    } break;

    case R16G16_Float: {
        return MTLPixelFormatRG16Float;
    } break;

    case R16G16B16A16_Float: {
        return MTLPixelFormatRGBA16Float;
    } break;

    case R32_Float: {
        return MTLPixelFormatR32Float;
    } break;

    case R32G32B32A32_Float: {
        return MTLPixelFormatRGBA32Float;
    } break;

    case R8G8B8A8_UNORM: {
        return MTLPixelFormatRGBA8Unorm;
    } break;

    case R8G8B8A8_sRGB: {
        return MTLPixelFormatRGBA8Unorm_sRGB;
    } break;

    case B8G8R8A8_UNORM: {
        return MTLPixelFormatBGRA8Unorm;
    } break;

    case B8G8R8A8_sRGB: {
        return MTLPixelFormatBGRA8Unorm_sRGB;
    } break;

    case BC1_RGBA_UNORM: {
        return MTLPixelFormatBC1_RGBA;
    } break;

    case BC1_RGBA_sRGB: {
        return MTLPixelFormatBC1_RGBA_sRGB;
    } break;

    case BC3_UNORM: {
        return MTLPixelFormatBC3_RGBA;
    } break;

    case BC3_sRGB: {
        return MTLPixelFormatBC3_RGBA_sRGB;
    } break;

    case BC4_UNORM: {
        return MTLPixelFormatBC4_RUnorm;
    } break;

    case BC5_UNORM: {
        return MTLPixelFormatBC5_RGUnorm;
    } break;

    case D32_Float: {
        return MTLPixelFormatDepth32Float;
    } break;

    case D32_Float_S8_UINT: {
        return MTLPixelFormatDepth32Float_Stencil8;
    } break;

    case TextureFormatNone: {
    } break;
    }

    DASSERT(false, "unsupported Metal texture format: %d", Format);

    return MTLPixelFormatInvalid;
}

static uint64_t
CbvOffset(uint64_t Offset)
{
    return ALIGN_UP(Offset, 256);
}

static uint32_t
RhiGetConstantBufferOffsetAlignment()
{
    return 256;
}

static uint32_t
RhiGetOptimalBufferCopyOffsetAlignment()
{
    return 256;
}

static void
MetalEndRender(rhi_cmdlist Cmd)
{
    if (Cmd->Render) {
        [Cmd->Render updateFence:Cmd->Fence afterStages:MTLRenderStageFragment];
        Cmd->Flags |= MetalFlag_FencePending;
        [Cmd->Render endEncoding];
        Cmd->Render = nil;

        for (uint32_t i = 0; i < RHI_MAX_RENDER_TARGETS; ++i) {
            if (Cmd->Pass.colorAttachments[i].texture)
                Cmd->Pass.colorAttachments[i].loadAction = MTLLoadActionLoad;
        }

        if (Cmd->Pass.depthAttachment.texture)
            Cmd->Pass.depthAttachment.loadAction = MTLLoadActionLoad;

        if (Cmd->Pass.stencilAttachment.texture)
            Cmd->Pass.stencilAttachment.loadAction = MTLLoadActionLoad;
    }
}

static void
MetalEndBlit(rhi_cmdlist Cmd)
{
    if (Cmd->Blit) {
        [Cmd->Blit updateFence:Cmd->Fence];
        Cmd->Flags |= MetalFlag_FencePending;
        [Cmd->Blit endEncoding];
        Cmd->Blit = nil;
    }
}

static id<MTLBlitCommandEncoder>
MetalBlit(rhi_cmdlist Cmd)
{
    DASSERT(Cmd->CommandBuffer);

    MetalEndRender(Cmd);

    if (!Cmd->Blit) {
        Cmd->Blit = [Cmd->CommandBuffer blitCommandEncoder];
        MetalCheck(Cmd->Blit, nil);
        Cmd->BlitEncoder = ++rhi->EncoderSerial;

        if (Cmd->Flags & MetalFlag_FencePending)
            [Cmd->Blit waitForFence:Cmd->Fence];
    }

    return Cmd->Blit;
}

static void
MetalWaitCmd(rhi_cmdlist Cmd)
{
    if (!Cmd->CommandBuffer)
        return;

    if (Cmd->CommandBuffer.status == MTLCommandBufferStatusCompleted)
        return;

#ifndef NDEBUG
    MTLCommandBufferStatus Status = Cmd->CommandBuffer.status;
    DASSERT(Status >= MTLCommandBufferStatusCommitted, "command list was not submitted");
#endif

    [Cmd->CommandBuffer waitUntilCompleted];
    ASSERT_ALWAYS(Cmd->CommandBuffer.status == MTLCommandBufferStatusCompleted, "Metal command failed: %s",
                  [[Cmd->CommandBuffer.error localizedDescription] UTF8String]);
}

static void
RhiWaitCmdList(rhi_cmdlist Cmd)
{
    DASSERT(!(rhi->Flags & State_FrameRecording), "submit commands before waiting for readback or destruction");
    DASSERT(Cmd && (Cmd->Flags & MetalFlag_Used), "invalid command list");

    MetalWaitCmd(Cmd);
}

static void
RhiCmdBeginMarker(rhi_cmdlist Cmd, const char* Name)
{
#if RHI_NAMES
    [Cmd->CommandBuffer pushDebugGroup:MetalString(Name)];
#endif
}

static void
RhiCmdEndMarker(rhi_cmdlist Cmd)
{
#if RHI_NAMES
    [Cmd->CommandBuffer popDebugGroup];
#endif
}
