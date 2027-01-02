static void
DisplayInit(alloc* Scratch, screen_info* Screen)
{
    Screen->Width   = 1920;
    Screen->Height  = 1080;
    Screen->Refresh = 60000;
}

static void
DisplayCreateOutputs()
{
    rhi_target Target = RhiCreateTarget("Output", App->Screen.Width, App->Screen.Height, SCREEN_FORMAT,
                                        (rhi_texture_usage)(TextureUsage_ColorTarget | TextureUsage_TransferSrc));
    App->Outputs[0] = Target.Texture;
    App->OutputViews[0] = Target.Color;
    App->OutputsCount = 1;
}

static void
DisplayReleaseOutputs()
{
    RhiDestroyRenderTargetView(App->OutputViews[0]);
    RhiDestroyTexture(App->Outputs[0]);
}

static bool
DisplayCanScanout()
{
    return false;
}

static void
DisplayRecordFrame(rhi_cmdlist Cmd, rhi_texture Screen)
{
}
