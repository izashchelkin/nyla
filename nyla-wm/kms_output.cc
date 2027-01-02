static void
KmsOpenRenderingCard()
{
    uint32_t Major = 0;
    uint32_t Minor = 0;
    ASSERT_ALWAYS(RhiGetDrmDevice(&Major, &Minor), "rendering GPU has no display node");

    KmsInitTty();

    DIR* Directory = opendir("/dev/dri");
    ASSERT_ALWAYS(Directory, "cannot list /dev/dri");

    App->Kms.Fd = -1;
    while (dirent* Entry = readdir(Directory)) {
        if (strncmp(Entry->d_name, "card", 4) != 0)
            continue;

        char Path[300];
        snprintf(Path, sizeof(Path), "/dev/dri/%s", Entry->d_name);

        struct stat Info{};
        if (stat(Path, &Info) != 0 || major(Info.st_rdev) != Major || minor(Info.st_rdev) != Minor)
            continue;

        App->Kms.Fd = open(Path, O_RDWR | O_CLOEXEC);
        ASSERT_ALWAYS(App->Kms.Fd >= 0, "cannot open %s: %s", Path, strerror(errno));
        break;
    }

    closedir(Directory);
    ASSERT_ALWAYS(App->Kms.Fd >= 0, "no card of the rendering GPU in /dev/dri");
}

static void
DisplayInit(alloc* Scratch, screen_info* Screen)
{
    KmsOpenRenderingCard();
    KmsInit(Scratch, Screen);

    App->Kms.Device = gbm_create_device(App->Kms.Fd);
    ASSERT_ALWAYS(App->Kms.Device, "cannot create scanout allocator: %s", strerror(errno));
    LOG("nyla-wm kms: scanout allocator %s", gbm_device_get_backend_name(App->Kms.Device));
}

static void
DisplayCreateOutputs()
{
    rhi_texture_usage Usage = (rhi_texture_usage)(TextureUsage_ColorTarget | TextureUsage_TransferSrc);

    uint64_t ImportModifiers[COUNT(App->Kms.Modifiers)];
    uint32_t ImportCount = RhiGetImportModifiers(SCREEN_FORMAT, Usage, ImportModifiers, COUNT(ImportModifiers));
    uint64_t Modifiers[COUNT(App->Kms.Modifiers)];
    uint32_t Count = 0;
    for (uint32_t i = 0; i < App->Kms.ModifiersCount; ++i) {
        for (uint32_t j = 0; j < ImportCount; ++j) {
            if (App->Kms.Modifiers[i] == ImportModifiers[j]) {
                Modifiers[Count++] = App->Kms.Modifiers[i];
                break;
            }
        }
    }

    ASSERT_ALWAYS(Count, "no scanout modifier the GPU can import for rendering");

    for (uint32_t i = 0; i < KMS_BUFFERS; ++i) {
        gbm_bo* Buffer = gbm_bo_create_with_modifiers2(App->Kms.Device, App->Screen.Width, App->Screen.Height,
                                                       KMS_FORMAT, Modifiers, Count,
                                                       GBM_BO_USE_SCANOUT | GBM_BO_USE_RENDERING);
        ASSERT_ALWAYS(Buffer, "cannot allocate scanout buffer: %s", strerror(errno));
        App->Kms.Buffers[i] = Buffer;

        rhi_shared_texture Import{};
        Import.Fd = gbm_bo_get_fd(Buffer);
        ASSERT_ALWAYS(Import.Fd >= 0, "cannot export scanout buffer: %s", strerror(errno));
        Import.Modifier = gbm_bo_get_modifier(Buffer);
        Import.Pitch = gbm_bo_get_stride_for_plane(Buffer, 0);
        Import.Offset = gbm_bo_get_offset(Buffer, 0);
        App->Outputs[i] = RhiImportTexture("Scanout", App->Screen.Width, App->Screen.Height, Usage, SCREEN_FORMAT,
                                           &Import);
        close(Import.Fd);
        ASSERT_ALWAYS(App->Outputs[i], "cannot import scanout buffer for rendering");
        App->OutputViews[i] = RhiCreateRenderTargetView("Scanout", App->Outputs[i], TextureFormatNone);

        drm_mode_fb_cmd2 Framebuffer{};
        Framebuffer.width = App->Screen.Width;
        Framebuffer.height = App->Screen.Height;
        Framebuffer.pixel_format = KMS_FORMAT;
        Framebuffer.flags = DRM_MODE_FB_MODIFIERS;
        Framebuffer.handles[0] = gbm_bo_get_handle_for_plane(Buffer, 0).u32;
        Framebuffer.pitches[0] = Import.Pitch;
        Framebuffer.offsets[0] = Import.Offset;
        Framebuffer.modifier[0] = Import.Modifier;
        ASSERT_ALWAYS(ioctl(App->Kms.Fd, DRM_IOCTL_MODE_ADDFB2, &Framebuffer) == 0, "ADDFB2 failed: %s", strerror(errno));
        App->Kms.Framebuffers[i] = Framebuffer.fb_id;

        LOG("nyla-wm kms: scanout %u fb %u size %ux%u logical %ux%u modifier 0x%llx pitch %u offset %u", i,
            Framebuffer.fb_id, App->Screen.Width, App->Screen.Height, App->LogicalWidth, App->LogicalHeight,
            (unsigned long long)Import.Modifier, Import.Pitch, Import.Offset);
    }

    App->OutputsCount = KMS_BUFFERS;
}

static void
DisplayReleaseOutputs()
{
    RhiWaitCmdList(RhiState->GraphicsQueue.Cmd);
    for (uint32_t i = 0; i < KMS_BUFFERS; ++i) {
        ioctl(App->Kms.Fd, DRM_IOCTL_MODE_RMFB, &App->Kms.Framebuffers[i]);
        RhiDestroyRenderTargetView(App->OutputViews[i]);
        RhiDestroyTexture(App->Outputs[i]);
        gbm_bo_destroy(App->Kms.Buffers[i]);
    }
}

static bool
DisplayCanScanout()
{
    return DisplayConnected() && !App->Kms.Modeset;
}

static void
DisplayRecordFrame(rhi_cmdlist Cmd, rhi_texture Screen)
{
    RhiCmdTransitionTexture(Cmd, Screen, TextureState_External);
}
