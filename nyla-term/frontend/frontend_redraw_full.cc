static void
RedrawInit(frontend* App, rhi_init_desc* Config)
{
    DASSERT(App && !Config->PreserveOutput);
}

static void
RedrawRow(frontend* App, cell_instance* Instances, uint32_t Row, uint32_t BgBegin, uint32_t BgEnd, uint32_t GlyphBegin,
          uint32_t GlyphEnd)
{
}

static void
RedrawRules(frontend* App, cell_instance* Instances, uint32_t BgBegin, uint32_t BgEnd, uint32_t Begin, uint32_t End)
{
}

static uint32_t
RedrawRowCount(frontend* App)
{
    return App->Screen.Rows + 1;
}

static uint32_t
RedrawCoverage(frontend* App)
{
    DASSERT(App);
    return 100;
}

static void
RedrawPass(frontend* App, rhi_cmdlist Cmd, redraw_frame* F)
{
    RhiSetClearColor(F->Clear.x, F->Clear.y, F->Clear.z);
    RhiPassBegin("Terminal", &F->Color, 1, nullptr, Pass_ClearColor);
    DrawFrame(App, Cmd, F);
    RhiPassEnd();
}
