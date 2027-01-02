#define INCLUDE_ASSETS
#define INCLUDE_FONTS
#define INCLUDE_UI
#include "commons/includer.cc"

#include "emulator-stm32h523/cortexm.cc"
#include "emulator-stm32h523/stm32h523_rcc.cc"
#include "emulator-stm32h523/stm32h523_icache.cc"
#include "emulator-stm32h523/stm32h523_gpio.cc"
#include "emulator-stm32h523/stm32h523_tim.cc"
#include "emulator-stm32h523/stm32h523_gpdma.cc"
#include "emulator-stm32h523/stm32h523_crc.cc"
#include "emulator-stm32h523/stm32h523_rng.cc"
#include "emulator-stm32h523/stm32h523_iwdg.cc"
#include "emulator-stm32h523/stm32h523.cc"
#include "emulator-stm32h523/cortexm_core.cc"
#include "emulator-stm32h523/cortexm_instructions.cc"
#include "emulator-stm32h523/cortexm_decode.cc"
#include "emulator-stm32h523/cortexm_disasm.cc"
#include "emulator-stm32h523/elf.cc"
#include "emulator-stm32h523/main.cc"
#include "emulator-stm32h523/debugger.cc"
#if defined(NYLA_HEADLESS)
#include "emulator-stm32h523/headless.cc"
#else
#include "emulator-stm32h523/windowed.cc"
#endif

#include "commons/includer.cc"
