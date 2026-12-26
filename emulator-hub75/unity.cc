#define INCLUDE_MATHS
#define INCLUDE_THREADS
#define INCLUDE_RHI
#include "commons/includer.cc"

#include "emulator-hub75/hub75.cc"
#include "emulator-hub75/emulator.cc"
#if defined(NYLA_HEADLESS)
#include "emulator-hub75/headless.cc"
#else
#include "emulator-hub75/windowed.cc"
#endif

#include "commons/includer.cc"
