#if !defined(BUILD_BACKEND)
#define FRONTEND
#endif

#define INCLUDE_TIMES
#define INCLUDE_FONTS_UNICODE
#if !defined(BUILD_BACKEND)
#define INCLUDE_CELLS
#endif
#if defined(FRONTEND) && (defined(__linux__) || defined(_WIN32))
#define INCLUDE_METRICS
#endif
#if defined(FRONTEND) && (!defined(NDEBUG) || defined(NYLA_INSTRUMENTED))
#define INCLUDE_DEBUG
#endif
#if defined(_WIN32)
#define INCLUDE_PROCESS
#endif
#include "commons/includer.cc"

#include "shared/structs.cc"
#include "shared/statics.cc"
#include "shared/cell.cc"
#include "shared/text.cc"
#include "shared/common.cc"
#if defined(_WIN32)
#include "shared/platform_windows.cc"
#elif defined(__APPLE__)
#include "shared/platform_macos.cc"
#include "shared/platform_posix.cc"
#else
#include "shared/platform_linux.cc"
#include "shared/platform_posix.cc"
#endif

#include "shared/theme.cc"

#if defined(BUILD_BACKEND)
#if defined(_WIN32)
#include "backend/backend_iocp.cc"
#include "backend/structs_windows.cc"
#else
#include "backend/structs_posix.cc"
#endif
#include "backend/structs.cc"
#include "backend/screen.cc"
#if defined(_WIN32)
#include "backend/pty_windows.cc"
#elif defined(__APPLE__)
#include "backend/pty_posix.cc"
#include "backend/pty_macos.cc"
#else
#include "backend/pty_posix.cc"
#include "backend/pty_linux.cc"
#endif
#include "backend/pty.cc"
#if defined(_WIN32)
#include "backend/backend_transport_windows.cc"
#else
#include "backend/backend_transport_posix.cc"
#endif
#include "backend/backend_transport.cc"
#include "backend/backend_snapshot.cc"
#include "backend/backend_search.cc"
#include "backend/backend.cc"
#if defined(_WIN32)
#include "backend/backend_windows.cc"
#else
#include "backend/backend_posix.cc"
#endif
#include "commons/includer.cc"
#endif

#if defined(FRONTEND)
#if defined(_WIN32)
#include "frontend/structs_windows.cc"
#else
#include "frontend/structs_posix.cc"
#if defined(__APPLE__)
#include "frontend/structs_input_macos.cc"
#else
#include "frontend/structs_input_linux.cc"
#endif
#endif
#if defined(NYLA_HEADLESS) || defined(__APPLE__)
#include "frontend/structs_frame_metrics_stub.cc"
#else
#include "frontend/structs_frame_metrics.cc"
#endif
#include "frontend/structs.cc"
#include "frontend/statics.cc"
#if defined(_WIN32)
#include "frontend/connection_windows.cc"
#else
#include "frontend/connection_posix.cc"
#endif
#include "frontend/connection.cc"
#include "frontend/profile.cc"
#if defined(_WIN32)
#include "frontend/profile_windows.cc"
#include "frontend/launcher_windows.cc"
#elif defined(__APPLE__)
#include "frontend/profile_posix.cc"
#include "frontend/launcher_macos.cc"
#include "frontend/launcher_posix.cc"
#else
#include "frontend/profile_posix.cc"
#include "frontend/launcher_linux.cc"
#include "frontend/launcher_posix.cc"
#endif
#include "frontend/launcher_startup.cc"
#include "frontend/draw.cc"
#if defined(NYLA_HEADLESS) || defined(__APPLE__)
#include "frontend/frontend_metrics_stub.cc"
#else
#include "frontend/frontend_metrics.cc"
#endif
#include "frontend/frontend_search.cc"
#include "frontend/frontend_session.cc"
#if defined(NYLA_RHI_METAL)
#include "frontend/frontend_redraw_full.cc"
#else
#include "frontend/frontend_redraw_partial.cc"
#endif
#include "frontend/frontend_renderer.cc"
#include "frontend/frontend_picker.cc"
#include "frontend/input_key.cc"
#if defined(__linux__)
#include "frontend/input_primary_linux.cc"
#else
#include "frontend/input_primary_stub.cc"
#endif
#include "frontend/input_key_actions.cc"
#if defined(_WIN32)
#include "frontend/input_windows_translate.cc"
#endif
#if defined(NYLA_HEADLESS)
#include "frontend/input_headless.cc"
#elif defined(_WIN32)
#include "frontend/input_windows.cc"
#elif defined(__APPLE__)
#include "frontend/input_macos.cc"
#else
#include "frontend/input_linux.cc"
#endif
#include "frontend/frontend.cc"

#include "commons/includer.cc"
#endif
