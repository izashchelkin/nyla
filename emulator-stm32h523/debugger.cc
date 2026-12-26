#define DEBUGGER_HISTORY      (64 << 10)
#define DEBUGGER_BREAKPOINTS  16
#define DEBUGGER_QUADS        (32 << 10)
#define DEBUGGER_WIDTH        1440
#define DEBUGGER_HEIGHT       900
#define DEBUGGER_STEP_LIMIT   (1u << 24)
#define DEBUGGER_FRAME_MICROS 50000
#define DEBUGGER_SLICE_MICROS 4000

#define DEBUGGER_SLEPT    0
#define DEBUGGER_EXECUTED 1
#define DEBUGGER_BREAK    2

#define DEBUGGER_BACKGROUND UI_HEX(0xF2F2F2)
#define DEBUGGER_PANEL      UI_HEX(0xFFFFFF)
#define DEBUGGER_HEADER     UI_HEX(0x5A6F8C)
#define DEBUGGER_TEXT       UI_HEX(0x000000)
#define DEBUGGER_DIM        UI_HEX(0x8D8D8D)
#define DEBUGGER_CHANGED    UI_HEX(0xD00000)
#define DEBUGGER_CURRENT    UI_HEX(0xFFF2A8)
#define DEBUGGER_SELECTED   UI_HEX(0xCFE0F7)
#define DEBUGGER_BREAKPOINT UI_HEX(0xC81E1E)
#define DEBUGGER_ERROR      UI_HEX(0xC00000)
#define DEBUGGER_GOOD       UI_HEX(0x1F7A1F)
#define DEBUGGER_SYMBOL     UI_HEX(0x1F4FA0)

struct debug_step
{
    uint64_t Cycles;
    uint32_t R[16];
    uint32_t Xpsr;
    uint32_t Control;
    uint32_t Primask;
    uint32_t Basepri;
    uint32_t Faultmask;
    uint32_t Hw1;
    uint32_t Hw2;
};

struct debug_symbol
{
    uint32_t    Value;
    uint32_t    Size;
    const char* Name;
};

struct debugger
{
    alloc         Load;
    alloc         Scratch;
    ui_context    Ui;
    ui_pack_font  Font;
    float         Line;
    float         Glyph;
    const char*   Path;
    debug_symbol* Symbols;
    uint32_t      SymbolCount;
    uint64_t      HistoryCount;
    int64_t       Selected;
    int64_t       HistoryScroll;
    uint32_t      Breakpoints[DEBUGGER_BREAKPOINTS];
    uint32_t      BreakpointCount;
    bool          Running;
    bool          Resume;
    bool          Fast;
    mcu_pace      Pace;
    uint64_t      HzMicros;
    uint64_t      HzCycles;
    float         Hz;
    debug_step    History[DEBUGGER_HISTORY];
};

static debugger Debugger{};

static int
DebugCompareSymbols(const void* A, const void* B)
{
    uint32_t X = ((debug_symbol*)A)->Value;
    uint32_t Y = ((debug_symbol*)B)->Value;
    return X < Y ? -1 : X > Y;
}

static void
DebugLoadSymbols()
{
    Debugger.Symbols     = nullptr;
    Debugger.SymbolCount = 0;

    byteview Bytes = McuElf;
    elf32_header* Header = (elf32_header*)Bytes.Data;
    if (Header->SectionSize != sizeof(elf32_section))
        return;

    if ((uint64_t)Header->SectionOffset + (uint64_t)Header->SectionCount * sizeof(elf32_section) > Bytes.Size)
        return;

    elf32_section* Sections = (elf32_section*)(Bytes.Data + Header->SectionOffset);

    for (uint32_t i = 0; i < Header->SectionCount; ++i) {
        elf32_section* Table = Sections + i;
        if (Table->Type != ELF_SHT_SYMTAB || Table->Link >= Header->SectionCount)
            continue;

        elf32_section* Strings = Sections + Table->Link;
        if ((uint64_t)Table->Offset + Table->Size > Bytes.Size || (uint64_t)Strings->Offset + Strings->Size > Bytes.Size)
            return;

        if (!Strings->Size || Bytes.Data[Strings->Offset + Strings->Size - 1])
            return;

        uint32_t Count = Table->Size / sizeof(elf32_symbol);
        Debugger.Symbols = PUSH_ALLOC(&Debugger.Load, debug_symbol, Count);

        for (uint32_t j = 0; j < Count; ++j) {
            elf32_symbol* Symbol = (elf32_symbol*)(Bytes.Data + Table->Offset) + j;
            uint32_t Type = Symbol->Info & 15;
            if ((Type != 1 && Type != 2) || !Symbol->Section || Symbol->Name >= Strings->Size)
                continue;

            char* Name = (char*)Bytes.Data + Strings->Offset + Symbol->Name;
            if (!*Name || *Name == '$')
                continue;

            Debugger.Symbols[Debugger.SymbolCount++] = debug_symbol{Symbol->Value & ~1u, Symbol->Size, Name};
        }

        qsort(Debugger.Symbols, Debugger.SymbolCount, sizeof(debug_symbol), DebugCompareSymbols);
        return;
    }
}

static debug_symbol*
DebugFindSymbol(uint32_t Address)
{
    uint32_t Low = 0;
    uint32_t High = Debugger.SymbolCount;

    while (Low < High) {
        uint32_t Middle = (Low + High) / 2;

        if (Debugger.Symbols[Middle].Value <= Address) {
            Low = Middle + 1;
        } else {
            High = Middle;
        }
    }

    if (!Low)
        return nullptr;

    debug_symbol* Symbol = Debugger.Symbols + Low - 1;
    uint32_t Offset = Address - Symbol->Value;
    if (Symbol->Size ? Offset >= Symbol->Size : Offset >= 4096)
        return nullptr;

    return Symbol;
}

static void
DebugSymbolize(uint32_t Address, char* Out, uint32_t Size)
{
    Out[0] = 0;

    debug_symbol* Symbol = DebugFindSymbol(Address);
    if (!Symbol)
        return;

    uint32_t Offset = Address - Symbol->Value;

    if (Offset) {
        snprintf(Out, Size, "<%s+0x%x>", Symbol->Name, Offset);
    } else {
        snprintf(Out, Size, "<%s>", Symbol->Name);
    }
}

static void
DebugExceptionName(uint32_t Exception, char* Out, uint32_t Size)
{
    const char* Names[16]{"thread", "reset", "nmi",   "hardfault", "memmanage", "busfault", "usagefault", "securefault",
                          "exc8",   "exc9",  "exc10", "svcall",    "debugmon",  "exc13",    "pendsv",     "systick"};

    if (Exception < 16) {
        snprintf(Out, Size, "%s", Names[Exception]);
        return;
    }

    uint32_t Irq = Exception - 16;

    if (Irq >= STM32_IRQ_GPDMA1 && Irq < STM32_IRQ_GPDMA1 + GPDMA_CHANNELS) {
        snprintf(Out, Size, "gpdma1_ch%u", Irq - STM32_IRQ_GPDMA1);
    } else if (Irq >= STM32_IRQ_GPDMA2 && Irq < STM32_IRQ_GPDMA2 + GPDMA_CHANNELS) {
        snprintf(Out, Size, "gpdma2_ch%u", Irq - STM32_IRQ_GPDMA2);
    } else if (Irq == STM32_IRQ_IWDG) {
        snprintf(Out, Size, "iwdg");
    } else if (Irq == STM32_IRQ_TIM6) {
        snprintf(Out, Size, "tim6");
    } else if (Irq == STM32_IRQ_TIM7) {
        snprintf(Out, Size, "tim7");
    } else if (Irq == STM32_IRQ_ICACHE) {
        snprintf(Out, Size, "icache");
    } else {
        snprintf(Out, Size, "irq%u", Irq);
    }
}

static bool
DebugHalf(uint32_t Address, uint32_t* Value)
{
    uint8_t* Memory = Stm32Memory(Address, 2);
    if (!Memory)
        return false;

    *Value = *(uint16_t*)Memory;
    return true;
}

static uint32_t
DebugItState(uint32_t Xpsr)
{
    return ((Xpsr >> 25) & 3) | ((Xpsr >> 10) & 0x3F) << 2;
}

static uint32_t
DebugItNext(uint32_t It, uint32_t Hw1)
{
    if ((Hw1 & 0xFF00) == 0xBF00 && (Hw1 & 15))
        return Hw1 & 0xFF;

    if (!(It & 7))
        return 0;

    return (It & 0xE0) | ((It << 1) & 0x1F);
}

static uint32_t
DebugFetch(uint32_t Address, uint32_t It, cortexm_disasm* Out, uint32_t* Hw1, uint32_t* Hw2)
{
    *Hw1 = 0;
    *Hw2 = 0;

    if (!DebugHalf(Address, Hw1)) {
        snprintf(Out->Text, sizeof(Out->Text), "<no memory>");
        Out->HasTarget = false;
        return 2;
    }

    if ((*Hw1 >> 11) >= 0x1D)
        DebugHalf(Address + 2, Hw2);

    return CortexmDisasm(Out, Address, *Hw1, *Hw2, It);
}

static void
DebugSnapshot(cortexm* Cpu, debug_step* Step)
{
    Step->Cycles = Cpu->Cycles;
    memcpy(Step->R, Cpu->R, sizeof(Step->R));
    Step->Xpsr      = CortexmFlags(Cpu) | 1u << 24 | (Cpu->It & 3) << 25 | (Cpu->It >> 2) << 10 | Cpu->Ipsr;
    Step->Control   = Cpu->Control;
    Step->Primask   = Cpu->Primask;
    Step->Basepri   = Cpu->Basepri;
    Step->Faultmask = Cpu->Faultmask;
    Step->Hw1       = 0;
    Step->Hw2       = 0;
    DebugHalf(Cpu->R[15], &Step->Hw1);

    if ((Step->Hw1 >> 11) >= 0x1D)
        DebugHalf(Cpu->R[15] + 2, &Step->Hw2);
}

static uint64_t
DebugOldest()
{
    return Debugger.HistoryCount > DEBUGGER_HISTORY ? Debugger.HistoryCount - DEBUGGER_HISTORY : 0;
}

static debug_step*
DebugHistory(uint64_t Index)
{
    return Debugger.History + Index % DEBUGGER_HISTORY;
}

static bool
DebugIsBreakpoint(uint32_t Address)
{
    for (uint32_t i = 0; i < Debugger.BreakpointCount; ++i) {
        if (Debugger.Breakpoints[i] == Address)
            return true;
    }

    return false;
}

static void
DebugToggleBreakpoint(uint32_t Address)
{
    for (uint32_t i = 0; i < Debugger.BreakpointCount; ++i) {
        if (Debugger.Breakpoints[i] == Address) {
            Debugger.Breakpoints[i] = Debugger.Breakpoints[--Debugger.BreakpointCount];
            return;
        }
    }

    if (Debugger.BreakpointCount < DEBUGGER_BREAKPOINTS)
        Debugger.Breakpoints[Debugger.BreakpointCount++] = Address;
}

static uint32_t
DebugCycle(bool Breaks, uint64_t Target)
{
    cortexm* Cpu = &Stm32.Cpu;

    if (Cpu->Halted)
        return DEBUGGER_SLEPT;

    if (Cpu->Stall) {
        CortexmStep(Cpu);
        return DEBUGGER_SLEPT;
    }

    if (!Cpu->Paired && CortexmTakeException(Cpu)) {
        CortexmTick(Cpu);
        return DEBUGGER_SLEPT;
    }

    if (Cpu->Sleeping) {
        CortexmInstruction(Cpu);
        CortexmTick(Cpu);
        BusSkipSleep(Cpu, Target);
        return DEBUGGER_SLEPT;
    }

    uint32_t Hw1 = 0;
    if (!CortexmIssue(Cpu, Cpu->Paired, &Hw1)) {
        Cpu->Paired = false;
        CortexmTick(Cpu);
        return DEBUGGER_SLEPT;
    }

    if (Breaks && Debugger.BreakpointCount && DebugIsBreakpoint(Cpu->R[15]))
        return DEBUGGER_BREAK;

    DebugSnapshot(Cpu, DebugHistory(Debugger.HistoryCount));
    ++Debugger.HistoryCount;
    CortexmExecute(Cpu, Hw1);

    if (!Cpu->Paired)
        CortexmTick(Cpu);

    return DEBUGGER_EXECUTED;
}

static void
DebugHalted()
{
    cortexm* Cpu = &Stm32.Cpu;
    Debugger.Running = false;

    if (Cpu->ExitCode == CORTEXM_EXIT_HALT && Debugger.HistoryCount) {
        Debugger.Selected      = (int64_t)Debugger.HistoryCount - 1;
        Debugger.HistoryScroll = 0;
    }
}

static void
DebugStep()
{
    cortexm* Cpu = &Stm32.Cpu;
    Debugger.Running       = false;
    Debugger.Selected      = -1;
    Debugger.HistoryScroll = 0;

    uint64_t Target = Cpu->Cycles + DEBUGGER_STEP_LIMIT;
    while (Cpu->Cycles < Target && !Cpu->Halted) {
        if (DebugCycle(false, Target) == DEBUGGER_EXECUTED)
            break;
    }

    while (Cpu->Stall && !Cpu->Halted)
        CortexmStep(Cpu);

    if (Cpu->Halted)
        DebugHalted();
}

static bool
DebugRunFor(uint64_t Micros)
{
    cortexm* Cpu = &Stm32.Cpu;
    uint64_t Start = GetMonoTimeMicros();
    uint64_t Target = Debugger.Fast ? UINT64_MAX : McuPaceTarget(&Debugger.Pace);
    bool Breaks = !Debugger.Resume;

    while (Debugger.Running && !Cpu->Halted && Cpu->Cycles < Target) {
        for (uint32_t i = 0; i < 4096 && !Cpu->Halted && Cpu->Cycles < Target; ++i) {
            uint32_t Result = DebugCycle(Breaks, Target);
            if (Result == DEBUGGER_BREAK) {
                Debugger.Running = false;
                break;
            }

            if (Result == DEBUGGER_EXECUTED) {
                Debugger.Resume = false;
                Breaks = true;
            }
        }

        if (GetMonoTimeMicros() - Start >= Micros)
            break;
    }

    uint64_t Now = GetMonoTimeMicros();
    if (Now - Debugger.HzMicros >= 250000) {
        Debugger.Hz       = (float)(Cpu->Cycles - Debugger.HzCycles) * 1e6f / (float)(Now - Debugger.HzMicros);
        Debugger.HzMicros = Now;
        Debugger.HzCycles = Cpu->Cycles;
    }

    if (Cpu->Halted)
        DebugHalted();

    return Cpu->Cycles >= Target;
}

static void
DebugStart()
{
    if (Stm32.Cpu.Halted)
        return;

    Debugger.Running       = true;
    Debugger.Selected      = -1;
    Debugger.HistoryScroll = 0;
    Debugger.Resume        = true;
    Debugger.Pace.Hclk     = 0;
    Debugger.HzMicros      = GetMonoTimeMicros();
    Debugger.HzCycles      = Stm32.Cpu.Cycles;
}

static void
DebugToggleFast()
{
    Debugger.Fast      = !Debugger.Fast;
    Debugger.Pace.Hclk = 0;
}

static void
DebugReset()
{
    bool Loaded = McuLoad(&Debugger.Load, Debugger.Path);
    ASSERT_ALWAYS(Loaded, "mcu: cannot load %s", Debugger.Path);

    DebugLoadSymbols();
    Debugger.HistoryCount  = 0;
    Debugger.Selected      = -1;
    Debugger.HistoryScroll = 0;
    Debugger.Running       = false;
    Debugger.Hz            = 0;
}

static void
DebugInit(const char* Path)
{
    Debugger.Path    = Path;
    Debugger.Load    = AllocAlloc(64 << 20);
    Debugger.Scratch = AllocAlloc(32 << 20);
    DebugReset();

    rhi_init_desc Rhi{};
    Rhi.Limits.CmdListsCount               = 1;
    Rhi.Limits.BuffersCount                = 6 + RHI_READBACK_BUFFERS;
    Rhi.Limits.ConstantBufferViewsCount    = 4;
    Rhi.Limits.TexturesCount               = RHI_OUTPUT_SLOTS + 4;
    Rhi.Limits.DepthStencilViewsCount      = 1;
    Rhi.Limits.RenderTargetViewsCount      = RHI_OUTPUT_SLOTS;
    Rhi.Limits.SampledTextureViewsCount    = 4;
    Rhi.Limits.SamplersCount               = 2;
    Rhi.Limits.ShadersCount                = 2;
    Rhi.Limits.GraphicsPipelinesCount      = 1;
    Rhi.Limits.ComputePipelinesCount       = 1;
    Rhi.Limits.AccelerationStructuresCount = 1;
    Rhi.Limits.MaxDrawCount                = 2;
    Rhi.Limits.MaxPassCount                = 1;
    Rhi.Limits.FrameConstantSize           = 64;
    Rhi.Limits.PassConstantSize            = 64;
    Rhi.Limits.DrawConstantSize            = sizeof(ui_draw_constant);
    RhiBootstrap(&Debugger.Scratch, &Rhi);

    UiInit(&Debugger.Ui, DEBUGGER_QUADS);
    UiRenderBootstrap(&Debugger.Ui, B8G8R8A8_sRGB, TextureFormatNone);
}

static void
DebugTextf(float X, float Y, uint32_t Color, const char* Format, ...)
{
    char Text[256];
    va_list Args;
    va_start(Args, Format);
    vsnprintf(Text, sizeof(Text), Format, Args);
    va_end(Args);

    UiText(&Debugger.Ui, X, Y, 1.0f, Color, Text);
}

static void
DebugPanel(ui_rect R, const char* Title)
{
    ui_context* Ui = &Debugger.Ui;
    float Header = Debugger.Line + 4;

    UiRect(Ui, R, DEBUGGER_PANEL);
    UiRectGloss(Ui, ui_rect{R.X, R.Y, R.W, Header}, Ui->Style.Header, 0.0f, false);
    UiRect(Ui, ui_rect{R.X, R.Y + Header - 1, R.W, 1}, Ui->Style.Separator);
    UiText(Ui, R.X + 8, R.Y + (Header - Ui->Font.LineHeight) * 0.5f, 1.0f, DEBUGGER_TEXT, Title);
    UiFrame(Ui, R, 1.0f, Ui->Style.Border);
}

static float
DebugContentTop(ui_rect R)
{
    return R.Y + Debugger.Line + 10;
}

static bool
DebugClicked(ui_rect R)
{
    ui_context* Ui = &Debugger.Ui;
    return Ui->MousePressed[UiMouse_Left] && UiMouseInRect(Ui, R);
}

static void
DebugDrawToolbar(float Width)
{
    ui_context* Ui = &Debugger.Ui;
    cortexm* Cpu = &Stm32.Cpu;
    float X = 8;
    float StatusY = 6 + (28 - Ui->Font.LineHeight) * 0.5f;

    if (UiButtonAt(Ui, ui_rect{X, 6, 88, 28}, "Step F10", nullptr))
        DebugStep();

    X += 96;

    if (UiButtonAt(Ui, ui_rect{X, 6, 88, 28}, Debugger.Running ? "Stop F5" : "Run F5", "run")) {
        if (Debugger.Running) {
            Debugger.Running = false;
        } else {
            DebugStart();
        }
    }

    X += 96;

    if (UiButtonAt(Ui, ui_rect{X, 6, 88, 28}, "Reset F2", nullptr))
        DebugReset();

    X += 96;

    if (UiButtonAt(Ui, ui_rect{X, 6, 88, 28}, Debugger.Fast ? "Real F6" : "Fast F6", "speed"))
        DebugToggleFast();

    X += 96;

    if (Debugger.Selected >= 0 && UiButtonAt(Ui, ui_rect{X, 6, 88, 28}, "Live Esc", nullptr))
        Debugger.Selected = -1;

    X += 104;

    if (Debugger.Running) {
        DebugTextf(X, StatusY, DEBUGGER_GOOD, "running  %.2f MHz  %s", Debugger.Hz / 1e6f, Debugger.Fast ? "fast" : "real time");
    } else if (Cpu->Halted && Cpu->ExitCode == CORTEXM_EXIT_HALT) {
        DebugTextf(X, StatusY, DEBUGGER_ERROR, "halted: %s", Cpu->HaltReason);
    } else if (Cpu->Halted) {
        DebugTextf(X, StatusY, Cpu->ExitCode ? DEBUGGER_ERROR : DEBUGGER_GOOD, "exited with code %d", Cpu->ExitCode);
    } else if (Cpu->Sleeping) {
        DebugTextf(X, StatusY, DEBUGGER_TEXT, "stopped (sleeping in wfi)");
    } else {
        DebugTextf(X, StatusY, DEBUGGER_TEXT, "stopped");
    }

    const char* Name = strrchr(Debugger.Path, '/');
    Name = Name ? Name + 1 : Debugger.Path;
    DebugTextf(Width - 8 - UiTextWidth(Ui, Name, (uint32_t)strlen(Name)), StatusY, DEBUGGER_DIM, "%s", Name);
}

static void
DebugDrawRegisters(ui_rect R, debug_step* View, debug_step* Previous)
{
    const char* Names[16]{"r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "sp", "lr", "pc"};
    char Text[64];

    if (Debugger.Selected >= 0) {
        DebugPanel(R, "registers (history)");
    } else {
        DebugPanel(R, "registers");
    }

    float X = R.X + 8;
    float Y = DebugContentTop(R);

    for (uint32_t i = 0; i < 16; ++i) {
        bool Changed = Previous && Previous->R[i] != View->R[i];
        DebugTextf(X, Y, Changed ? DEBUGGER_CHANGED : DEBUGGER_TEXT, "%-4s%08x %11u", Names[i], View->R[i], View->R[i]);
        Y += Debugger.Line;
    }

    Y += Debugger.Line / 2;

    const char* Flags = "NZCVQ";
    DebugTextf(X, Y, DEBUGGER_HEADER, "flags");

    for (uint32_t i = 0; i < 5; ++i) {
        uint32_t Bit = 1u << (31 - i);
        bool Set = View->Xpsr & Bit;
        bool Changed = Previous && ((Previous->Xpsr ^ View->Xpsr) & Bit);
        uint32_t Color = Changed ? DEBUGGER_CHANGED : (Set ? DEBUGGER_TEXT : DEBUGGER_DIM);
        DebugTextf(X + Debugger.Glyph * (7 + i * 2), Y, Color, "%c", Set ? Flags[i] : (char)(Flags[i] | 0x20));
    }

    DebugTextf(X + Debugger.Glyph * 18, Y, DEBUGGER_DIM, "ge %x", (View->Xpsr >> 16) & 15);
    Y += Debugger.Line;

    DebugTextf(X, Y, DEBUGGER_TEXT, "xpsr %08x", View->Xpsr);
    Y += Debugger.Line;

    uint32_t Ipsr = View->Xpsr & 0x1FF;
    DebugExceptionName(Ipsr, Text, sizeof(Text));
    DebugTextf(X, Y, DEBUGGER_TEXT, "mode %s %s %s", Ipsr ? "handler" : "thread", (View->Control & 1) && !Ipsr ? "unpriv" : "priv",
               (View->Control & 2) && !Ipsr ? "psp" : "msp");
    Y += Debugger.Line;

    DebugTextf(X, Y, Ipsr ? DEBUGGER_CHANGED : DEBUGGER_TEXT, "ipsr %u %s", Ipsr, Text);
    Y += Debugger.Line;

    uint32_t It = DebugItState(View->Xpsr);
    DebugTextf(X, Y, DEBUGGER_TEXT, "primask %u faultmask %u", View->Primask, View->Faultmask);
    Y += Debugger.Line;

    DebugTextf(X, Y, DEBUGGER_TEXT, "basepri %02x control %x it %02x", View->Basepri, View->Control, It);
    Y += Debugger.Line;

    DebugTextf(X, Y, DEBUGGER_TEXT, "cycle %" PRIu64, View->Cycles);
    Y += Debugger.Line;

    if (Debugger.Selected >= 0)
        DebugTextf(X, Y, DEBUGGER_CHANGED, "step %" PRId64 " of %" PRIu64, Debugger.Selected + 1, Debugger.HistoryCount);
}

static uint32_t
DebugDisasmStart(uint32_t Pc, uint32_t* Lines, uint32_t* Its, uint32_t Before)
{
    debug_symbol* Symbol = DebugFindSymbol(Pc);
    uint32_t Address = Symbol && Pc - Symbol->Value < 4096 ? Symbol->Value : Pc;
    uint32_t Count = 0;
    uint32_t It = 0;

    while (Address < Pc) {
        cortexm_disasm Disasm{};
        uint32_t Hw1 = 0;
        uint32_t Hw2 = 0;
        Lines[Count % Before] = Address;
        Its[Count % Before] = It;
        ++Count;

        Address += DebugFetch(Address, It, &Disasm, &Hw1, &Hw2);
        It = DebugItNext(It, Hw1);
    }

    if (Address != Pc)
        return 0;

    return MIN(Count, Before);
}

static void
DebugDrawDisasm(ui_rect R, debug_step* View)
{
    ui_context* Ui = &Debugger.Ui;
    uint32_t Pc = View->R[15];
    uint32_t Before[8];
    uint32_t Its[8];
    uint32_t Previous = DebugDisasmStart(Pc, Before, Its, 8);
    uint32_t Address = Pc;
    uint32_t It = DebugItState(View->Xpsr);
    char Symbol[96];
    char Extra[128];

    for (uint32_t i = 0; i < Previous; ++i) {
        if (Before[i] < Address) {
            Address = Before[i];
            It = Its[i];
        }
    }

    DebugPanel(R, "disassembly  (click a line to toggle a breakpoint)");
    UiPushClipRect(Ui, ui_rect{R.X + 1, R.Y + 1, R.W - 2, R.H - 2});

    float Y = DebugContentTop(R);
    float X = R.X + 8;

    while (Y + Debugger.Line <= R.Y + R.H) {
        debug_symbol* Start = DebugFindSymbol(Address);
        if (Start && Start->Value == Address) {
            DebugTextf(X, Y, DEBUGGER_SYMBOL, "<%s>:", Start->Name);
            Y += Debugger.Line;

            if (Y + Debugger.Line > R.Y + R.H)
                break;
        }

        cortexm_disasm Disasm{};
        uint32_t Hw1 = 0;
        uint32_t Hw2 = 0;
        if (Address == Pc)
            It = DebugItState(View->Xpsr);

        uint32_t Size = DebugFetch(Address, It, &Disasm, &Hw1, &Hw2);
        ui_rect Line{R.X, Y - 1, R.W, Debugger.Line};

        if (Address == Pc)
            UiRect(Ui, Line, DEBUGGER_CURRENT);

        if (DebugClicked(Line))
            DebugToggleBreakpoint(Address);

        if (DebugIsBreakpoint(Address))
            UiCircle(Ui, float2{X + 5, Y + Debugger.Line / 2 - 1}, 5, DEBUGGER_BREAKPOINT);

        char Raw[16];

        if (Size == 4) {
            snprintf(Raw, sizeof(Raw), "%04x %04x", Hw1, Hw2);
        } else {
            snprintf(Raw, sizeof(Raw), "%04x", Hw1);
        }

        Extra[0] = 0;

        if (Disasm.HasTarget) {
            DebugSymbolize(Disasm.Target, Symbol, sizeof(Symbol));

            uint8_t* Literal = Stm32Memory(Disasm.Target, 4);
            bool Load = !strncmp(Disasm.Text, "ldr", 3);

            if (Load && Literal) {
                snprintf(Extra, sizeof(Extra), "; =0x%08x %s", *(uint32_t*)Literal, Symbol);
            } else {
                snprintf(Extra, sizeof(Extra), "%s", Symbol);
            }
        }

        DebugTextf(X + 16, Y, Address == Pc ? DEBUGGER_TEXT : DEBUGGER_DIM, "%08x", Address);
        DebugTextf(X + 16 + Debugger.Glyph * 10, Y, DEBUGGER_DIM, "%s", Raw);
        DebugTextf(X + 16 + Debugger.Glyph * 21, Y, DEBUGGER_TEXT, "%s", Disasm.Text);
        DebugTextf(X + 16 + Debugger.Glyph * 49, Y, DEBUGGER_SYMBOL, "%s", Extra);

        Address += Size;
        It = DebugItNext(It, Hw1);
        Y += Debugger.Line;
    }

    UiPopClipRect(Ui);
}

static void
DebugDrawHistory(ui_rect R)
{
    ui_context* Ui = &Debugger.Ui;
    uint64_t Oldest = DebugOldest();
    uint64_t Count = Debugger.HistoryCount - Oldest;
    float Top = DebugContentTop(R);
    int64_t Rows = (int64_t)((R.Y + R.H - Top) / Debugger.Line);
    int64_t MaxScroll = MAX((int64_t)Count - Rows, 0);

    DebugPanel(R, "history  (newest at the bottom, up/down to scrub)");

    if (UiMouseInRect(Ui, R) && Ui->Wheel) {
        Debugger.HistoryScroll += Ui->Wheel * 3;
        Ui->Wheel = 0;
    }

    if (Debugger.Selected >= 0) {
        int64_t FromEnd = (int64_t)Debugger.HistoryCount - 1 - Debugger.Selected;

        if (FromEnd < Debugger.HistoryScroll)
            Debugger.HistoryScroll = FromEnd;

        if (FromEnd >= Debugger.HistoryScroll + Rows)
            Debugger.HistoryScroll = FromEnd - Rows + 1;
    }

    Debugger.HistoryScroll = CLAMP(Debugger.HistoryScroll, (int64_t)0, MaxScroll);

    int64_t Last = (int64_t)Debugger.HistoryCount - 1 - Debugger.HistoryScroll;
    int64_t First = MAX(Last - Rows + 1, (int64_t)Oldest);
    float X = R.X + 8;
    float Y = Top;
    char Symbol[96];

    UiPushClipRect(Ui, ui_rect{R.X + 1, R.Y + 1, R.W - 2, R.H - 2});

    for (int64_t row = First; row <= Last; ++row) {
        debug_step* Step = DebugHistory((uint64_t)row);
        ui_rect Line{R.X, Y - 1, R.W, Debugger.Line};

        if (row == Debugger.Selected)
            UiRect(Ui, Line, DEBUGGER_SELECTED);

        if (DebugClicked(Line)) {
            Debugger.Selected = row;
            Debugger.Running  = false;
        }

        cortexm_disasm Disasm{};
        CortexmDisasm(&Disasm, Step->R[15], Step->Hw1, Step->Hw2, DebugItState(Step->Xpsr));
        DebugSymbolize(Step->R[15], Symbol, sizeof(Symbol));

        DebugTextf(X, Y, DEBUGGER_DIM, "%10" PRIu64, Step->Cycles);
        DebugTextf(X + Debugger.Glyph * 11, Y, DEBUGGER_TEXT, "%08x", Step->R[15]);
        DebugTextf(X + Debugger.Glyph * 21, Y, DEBUGGER_TEXT, "%s", Disasm.Text);
        DebugTextf(X + Debugger.Glyph * 49, Y, DEBUGGER_SYMBOL, "%s", Symbol);
        Y += Debugger.Line;
    }

    UiPopClipRect(Ui);
}

static void
DebugDrawPeripherals(ui_rect R)
{
    ui_context* Ui = &Debugger.Ui;
    cortexm* Cpu = &Stm32.Cpu;
    uint32_t* Rcc = Stm32.Rcc.Rcc;
    float X = R.X + 8;
    float Y = DebugContentTop(R);
    char Text[256];

    DebugPanel(R, "peripherals (live)");
    UiPushClipRect(Ui, ui_rect{R.X + 1, R.Y + 1, R.W - 2, R.H - 2});

    DebugTextf(X, Y, DEBUGGER_TEXT, "rcc   hclk %.1f MHz  timer /%u", Stm32.Rcc.Hclk / 1e6f, Stm32.Rcc.TimerDivider);
    Y += Debugger.Line;

    DebugTextf(X, Y, DEBUGGER_DIM, "      ahb1 %08x ahb2 %08x apb1 %08x", Rcc[RCC_AHB1ENR / 4], Rcc[RCC_AHB2ENR / 4],
               Rcc[RCC_APB1ENR / 4]);
    Y += Debugger.Line;

    uint32_t Acr = Stm32.Rcc.Flash[FLASH_ACR / 4];
    stm32_icache* Cache = &Stm32.Icache;
    const char* Mode = !(Cache->Cr & ICACHE_EN) ? "off" : (Cache->Cr & ICACHE_WAYSEL) ? "2-way" : "direct";
    DebugTextf(X, Y, DEBUGGER_TEXT, "flash %u WS  prefetch %s  icache %s", Acr & 15, (Acr & 256) ? "on" : "off", Mode);
    Y += Debugger.Line;

    if (Cache->Cr & (ICACHE_HITMEN | ICACHE_MISSMEN)) {
        DebugTextf(X, Y, DEBUGGER_DIM, "      hits %u  misses %u", Cache->Hits, Cache->Misses);
        Y += Debugger.Line;
    }

    for (uint32_t port = 0; port < STM32_GPIO_COUNT; ++port) {
        if (!Stm32Clocked(STM32_GPIOA + port))
            continue;

        stm32_gpio* Gpio = Stm32.Gpio + port;
        uint32_t Idr = GpioIdr(Gpio, Gpio->Odr);
        DebugTextf(X, Y, DEBUGGER_TEXT, "gpio%c moder %08x odr %04x idr %04x", 'a' + port, Gpio->Moder, Gpio->Odr, Idr);
        Y += Debugger.Line;
    }

    stm32_tim* Tims[2]{&Stm32.Tim6, &Stm32.Tim7};

    for (uint32_t i = 0; i < 2; ++i) {
        if (!Stm32Clocked(STM32_TIM6 + i))
            continue;

        stm32_tim* Tim = Tims[i];
        DebugTextf(X, Y, (Tim->Cr1 & TIM_CR1_CEN) ? DEBUGGER_TEXT : DEBUGGER_DIM, "tim%u  cr1 %03x cnt %04x psc %04x arr %04x sr %x",
                   6 + i, Tim->Cr1, Tim->Cnt, Tim->Psc, Tim->Arr, Tim->Sr);
        Y += Debugger.Line;
    }

    for (uint32_t dma = 0; dma < 2; ++dma) {
        if (!Stm32Clocked(STM32_GPDMA1 + dma))
            continue;

        for (uint32_t i = 0; i < GPDMA_CHANNELS; ++i) {
            stm32_gpdma_channel* Channel = Stm32.Gpdma[dma].Channels + i;
            if (!Channel->Cr && !Channel->Flags && !Channel->Br1)
                continue;

            DebugTextf(X, Y, (Channel->Cr & GPDMA_CR_EN) ? DEBUGGER_TEXT : DEBUGGER_DIM, "dma%u.%u cr %05x br1 %04x fl %04x", dma + 1, i,
                       Channel->Cr, Channel->Br1 & 0xFFFF, Channel->Flags);
            Y += Debugger.Line;

            DebugTextf(X, Y, DEBUGGER_DIM, "      sar %08x dar %08x llr %08x", Channel->Sar, Channel->Dar, Channel->Llr);
            Y += Debugger.Line;
        }
    }

    if (Stm32.Iwdg.Running) {
        DebugTextf(X, Y, DEBUGGER_TEXT, "iwdg  counter %03x rlr %03x pr %u", Stm32.Iwdg.Counter, Stm32.Iwdg.Rlr, Stm32.Iwdg.Pr);
        Y += Debugger.Line;
    }

    DebugTextf(X, Y, (Cpu->SystCsr & 1) ? DEBUGGER_TEXT : DEBUGGER_DIM, "systick csr %05x rvr %06x cvr %06x", Cpu->SystCsr,
               Cpu->SystRvr, Cpu->SystCvr);
    Y += Debugger.Line * 1.5f;

    const char* Labels[3]{"pending", "active", "enabled"};
    uint8_t* Sets[3]{Cpu->Pending, Cpu->Active, Cpu->Enabled};

    for (uint32_t set = 0; set < 3; ++set) {
        uint32_t Length = (uint32_t)snprintf(Text, sizeof(Text), "%-8s", Labels[set]);
        bool Any = false;

        for (uint32_t exc = 1; exc < CORTEXM_EXCEPTIONS && Length < sizeof(Text); ++exc) {
            if (!Sets[set][exc])
                continue;

            char Name[32];
            DebugExceptionName(exc, Name, sizeof(Name));
            Length += (uint32_t)snprintf(Text + Length, sizeof(Text) - Length, " %s", Name);
            Any = true;
        }

        if (!Any)
            snprintf(Text + Length, sizeof(Text) - Length, " -");

        DebugTextf(X, Y, Any ? DEBUGGER_TEXT : DEBUGGER_DIM, "%s", Text);
        Y += Debugger.Line;
    }

    UiPopClipRect(Ui);
}

static void
DebugDrawConsole(ui_rect R)
{
    ui_context* Ui = &Debugger.Ui;
    cortexm* Cpu = &Stm32.Cpu;
    uint32_t Size = sizeof(Cpu->Console);
    uint32_t End = Cpu->ConsoleLength;
    uint32_t Begin = End > Size ? End - Size : 0;
    float Top = DebugContentTop(R);
    uint32_t Rows = (uint32_t)((R.Y + R.H - Top) / Debugger.Line);
    uint32_t Columns = (uint32_t)((R.W - 16) / Debugger.Glyph);

    DebugPanel(R, "semihosting output");

    uint32_t Start = End;
    uint32_t Lines = 0;

    while (Start > Begin) {
        if (Cpu->Console[(Start - 1) % Size] == '\n' && Start != End && ++Lines >= Rows)
            break;

        --Start;
    }

    UiPushClipRect(Ui, ui_rect{R.X + 1, R.Y + 1, R.W - 2, R.H - 2});

    float Y = Top;
    char Line[256];
    uint32_t Length = 0;

    for (uint32_t at = Start; at <= End; ++at) {
        char Character = at < End ? Cpu->Console[at % Size] : '\n';

        if (Character != '\n' && Length < MIN(Columns, (uint32_t)sizeof(Line) - 1)) {
            Line[Length++] = Character;
            continue;
        }

        if (Character != '\n')
            continue;

        if (Length || at < End) {
            Line[Length] = 0;
            UiText(Ui, R.X + 8, Y, 1.0f, DEBUGGER_TEXT, Line);
            Y += Debugger.Line;
        }

        Length = 0;
    }

    UiPopClipRect(Ui);
}

static void
DebugInput()
{
    ui_context* Ui = &Debugger.Ui;
    bool* Pressed = Ui->KeyPressed;

    if (Pressed[Key_F10] || Pressed[Key_S])
        DebugStep();

    if (Pressed[Key_F5] || Pressed[Key_R]) {
        if (Debugger.Running) {
            Debugger.Running = false;
        } else {
            DebugStart();
        }
    }

    if (Pressed[Key_F2])
        DebugReset();

    if (Pressed[Key_F6])
        DebugToggleFast();

    if (Pressed[Key_Escape])
        Debugger.Selected = -1;

    if (!Debugger.HistoryCount)
        return;

    int64_t Newest = (int64_t)Debugger.HistoryCount - 1;
    int64_t Oldest = (int64_t)DebugOldest();

    if (Pressed[Key_ArrowUp]) {
        Debugger.Running  = false;
        Debugger.Selected = Debugger.Selected < 0 ? Newest : MAX(Debugger.Selected - 1, Oldest);
    }

    if (Pressed[Key_ArrowDown] && Debugger.Selected >= 0)
        Debugger.Selected = Debugger.Selected < Newest ? Debugger.Selected + 1 : -1;
}

static void
DebugDraw(float Width, float Height)
{
    ui_context* Ui = &Debugger.Ui;
    cortexm* Cpu = &Stm32.Cpu;

    Debugger.Glyph = UiTextWidth(Ui, "0", 1);
    Debugger.Line  = Ui->Font.LineHeight + 2;

    DebugInput();
    UiRect(Ui, ui_rect{0, 0, Width, Height}, DEBUGGER_BACKGROUND);
    DebugDrawToolbar(Width);

    debug_step Live{};
    debug_step* View = &Live;
    debug_step* Previous = Debugger.HistoryCount ? DebugHistory(Debugger.HistoryCount - 1) : nullptr;
    DebugSnapshot(Cpu, &Live);

    if (Debugger.Selected >= 0 && (uint64_t)Debugger.Selected >= DebugOldest()) {
        View = DebugHistory((uint64_t)Debugger.Selected);
        Previous = (uint64_t)Debugger.Selected > DebugOldest() ? DebugHistory((uint64_t)Debugger.Selected - 1) : nullptr;
    } else {
        Debugger.Selected = -1;
    }

    if (Debugger.Running)
        Previous = nullptr;

    float Body = Height - 50;
    float Registers = Debugger.Glyph * 27 + 16;
    float Peripherals = Debugger.Glyph * 50 + 16;
    float Middle = MAX(Width - 32 - Registers - Peripherals, 0.0f);
    float Code = floorf(Body * 0.5f) - 4;
    float Devices = floorf(Body * 0.58f) - 4;
    float MiddleX = 16 + Registers;
    float RightX = MiddleX + Middle + 8;

    DebugDrawRegisters(ui_rect{8, 42, Registers, Body}, View, Previous);
    DebugDrawDisasm(ui_rect{MiddleX, 42, Middle, Code}, View);
    DebugDrawHistory(ui_rect{MiddleX, 50 + Code, Middle, Body - Code - 8});
    DebugDrawPeripherals(ui_rect{RightX, 42, Peripherals, Devices});
    DebugDrawConsole(ui_rect{RightX, 50 + Devices, Peripherals, Body - Devices - 8});
}

static void
DebugRender(rhi_cmdlist Cmd, rhi_render_target_view View, rhi_texture Target)
{
    RewindAlloc(&Debugger.Scratch);

    rhi_texture_info Info = RhiGetTextureInfo(Target);
    float Scale = WinGetPixelScale();
    if (!Debugger.Font.Scale120) {
        UiPackFontBuild(&Debugger.Font, &Debugger.Scratch, (uint32_t)roundf(Scale * 120.0f), WinGetSubpixelOrder());
        if (Debugger.Font.Text.Texture)
            UiRenderSetFont(&Debugger.Ui, Debugger.Font.Text.View, &Debugger.Font.Font);
    }

    UiBeginFrame(&Debugger.Ui, Info.Width, Info.Height, Scale, float2{});
    DebugDraw(Info.Width / Scale, Info.Height / Scale);
    UiEndFrame(&Debugger.Ui);

    UiPackFontUpload(&Debugger.Font, Cmd);
    UiRenderUpload(&Debugger.Ui, Cmd);
    RhiCmdTransitionTexture(Cmd, Target, TextureState_ColorTarget);
    RhiSetClearColor(0.888f, 0.888f, 0.888f);
    RhiPassBegin("Debugger", &View, 1, nullptr, Pass_ClearColor);
    UiRenderDraw(&Debugger.Ui, Cmd);
    RhiPassEnd();
}
