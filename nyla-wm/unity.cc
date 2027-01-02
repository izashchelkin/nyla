#define INCLUDE_TIMES
#define INCLUDE_WAYLAND_WIRE
#define INCLUDE_LIBINPUT
#define INCLUDE_XKBCOMMON
#define INCLUDE_DRM
#define INCLUDE_UI
#define INCLUDE_FONTS
#define INCLUDE_METRICS_RING
#define INCLUDE_GBM
#define INCLUDE_PROCESS
#include "commons/includer.cc"

#include "protocol.cc"
#include "structs.cc"
#include "statics.cc"
#include "cursors.cc"
#include "io_uring.cc"
#include "wayland.cc"
#include "layout.cc"
#include "backbuffer.cc"
#include "protocols/linux_drm_syncobj.cc"
#include "protocols/linux_dmabuf.cc"
#include "protocols/viewporter.cc"
#include "protocols/presentation_time.cc"
#include "protocols/xdg_output.cc"
#include "protocols/layer_shell.cc"
#include "protocols/session_lock.cc"
#include "protocols/kde_decoration.cc"
#include "protocols/image_copy_capture.cc"
#include "windows.cc"
#include "menu.cc"
#include "input.cc"
#include "protocols/xdg_decoration.cc"
#include "protocols/xdg_activation.cc"
#include "protocols/primary_selection.cc"
#include "protocols/data_control.cc"
#include "protocols/cursor_shape.cc"
#include "connection.cc"
#include "processes.cc"
#include "frame_clock.cc"
#if defined(BUILD_KMS)
#include "libinput.cc"
#include "kms.cc"
#include "kms_cursor.cc"
#else
#include "headless.cc"
#endif
#include "frame_copy.cc"
#if defined(BUILD_KMS)
#include "kms_output.cc"
#else
#include "headless_output.cc"
#endif
#include "bar.cc"
#include "draw.cc"
#include "loop.cc"
#include "session.cc"

#include "commons/includer.cc"
