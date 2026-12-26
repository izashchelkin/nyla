#if defined(INCLUDER_TAIL_LIBMAIN)

#if defined(DEVICE_PROFILE_STM32H523)
#include "commons/libmain_cortexm.cc"
#else
#include "commons/libmain.cc"
#if defined(INCLUDER_WINDOWED) && defined(_WIN32)
#include "commons/libmain_windowed_windows.cc"
#elif defined(INCLUDER_WINDOWED)
#include "commons/libmain_windowed_posix.cc"
#elif defined(_WIN32)
#include "commons/libmain_windows.cc"
#else
#include "commons/libmain_posix.cc"
#endif
#endif
#undef INCLUDER_TAIL_LIBMAIN
#undef INCLUDER_WINDOWED

#elif defined(INCLUDER_DONE)

#error commons/includer.cc is included once before the application sources and optionally once after them

#else

#define INCLUDER_DONE

#if defined(DEVICE_PROFILE_STM32H523)

#if defined(INCLUDE_WINS) || defined(INCLUDE_RHI) || defined(INCLUDE_FONTS) || defined(INCLUDE_UI)
#error Stm32h523 device profile has no graphics
#endif

#if defined(INCLUDE_MATHS) || defined(INCLUDE_THREADS) || defined(INCLUDE_TIMES) || defined(INCLUDE_PROCESS) || \
    defined(INCLUDE_SAVES) || defined(INCLUDE_TABLES) || defined(INCLUDE_ASSETS) || defined(INCLUDE_HASHES) || \
    defined(INCLUDE_COMPRESSION) || defined(INCLUDE_STB_IMAGE) || defined(INCLUDE_FONTS_PACK) || \
    defined(INCLUDE_FONTS_UNICODE) || defined(INCLUDE_WAYLAND) || defined(INCLUDE_WAYLAND_WIRE) || \
    defined(INCLUDE_AUDIO) || defined(INCLUDE_GAMEPADS) || defined(INCLUDE_UI_TEXTEDIT) || \
    defined(INCLUDE_METRICS) || defined(INCLUDE_METRICS_RING) || defined(INCLUDE_CRYPT) || \
    defined(INCLUDE_XKBCOMMON) || defined(INCLUDE_LIBINPUT) || defined(INCLUDE_DRM) || defined(INCLUDE_GBM) || \
    defined(INCLUDE_FREETYPE) || defined(INCLUDE_SPIRV_CROSS) || defined(INCLUDE_RANDOM)
#error Requested feature needs a host device profile
#endif

#include <stdint.h>
#include <stddef.h>

#include "commons/device_profile/device_profile.cc"
#include "commons/device_profile/device_profile_stm32h523.cc"
#include "commons/intrin.cc"
#include "commons/maths/maths.cc"

#if defined(INCLUDE_DEBUG)
#include "commons/debug/debug_cortexm.cc"
#endif

#else

#if defined(INCLUDE_UI)
#define INCLUDE_RHI
#define INCLUDE_MATHS
#define INCLUDE_FONTS_UNICODE
#endif

#if defined(INCLUDE_UI_TEXTEDIT)
#define INCLUDE_FONTS_UNICODE
#endif

#if defined(INCLUDE_FONTS)
#define INCLUDE_RHI
#define INCLUDE_MATHS
#define INCLUDE_FONTS_PACK
#define INCLUDE_FONTS_UNICODE
#endif

#if defined(INCLUDE_RHI)
#define INCLUDE_WINS
#define INCLUDE_ASSETS
#if defined(NYLA_HEADLESS)
#define INCLUDE_DEBUG
#endif
#endif

#if defined(INCLUDE_WINS)
#define INCLUDE_TIMES
#if !defined(NYLA_HEADLESS)
#define INCLUDER_WINDOWED
#if defined(__linux__)
#define INCLUDE_WAYLAND
#define INCLUDE_XKBCOMMON
#endif
#endif
#endif

#if defined(INCLUDE_WAYLAND)
#define INCLUDE_WAYLAND_WIRE
#endif

#if defined(INCLUDE_AUDIO)
#define INCLUDE_THREADS
#define INCLUDE_TIMES
#define INCLUDE_ASSETS
#endif

#if defined(INCLUDE_GAMEPADS)
#define INCLUDE_MATHS
#endif

#if defined(INCLUDE_TABLES)
#define INCLUDE_SAVES
#endif

#if defined(INCLUDE_METRICS_RING)
#define INCLUDE_METRICS
#endif

#if defined(INCLUDE_METRICS)
#define INCLUDE_TIMES
#endif

#if defined(INCLUDE_GBM)
#define INCLUDE_DRM
#endif

#if defined(INCLUDE_PROCESS) && defined(_WIN32)
#error INCLUDE_PROCESS needs Linux or macOS
#endif

#if defined(INCLUDE_METRICS) && defined(__APPLE__)
#error INCLUDE_METRICS needs Linux or Windows
#endif

#if defined(NYLA_RHI_D3D12) || defined(NYLA_RHI_METAL) || defined(NYLA_RHI_VULKAN)
#error NYLA_RHI_* follows the platform: windows d3d12, macos metal, linux vulkan
#endif

#if defined(_WIN32)
#define NYLA_RHI_D3D12
#elif defined(__APPLE__)
#define NYLA_RHI_METAL
#elif defined(__linux__)
#define NYLA_RHI_VULKAN
#else
#error unsupported platform
#endif

#if defined(NYLA_RHI_D3D12)
#define RHI_SHADER_EXTENSION dxil
#elif defined(NYLA_RHI_METAL)
#define RHI_SHADER_EXTENSION metal
#else
#define RHI_SHADER_EXTENSION spv
#endif
#define RHI_SHADER_QUOTE(Text)  #Text
#define RHI_SHADER_STRING(Text) RHI_SHADER_QUOTE(Text)
#define RHI_SHADER(Name)        RHI_SHADER_STRING(Name.RHI_SHADER_EXTENSION.inc)

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0a00
#endif
#endif

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdarg.h>
#include <errno.h>
#include <time.h>
#include <limits.h>
#include <inttypes.h>
#include <wchar.h>
#include <wctype.h>
#include <locale.h>
#include <ctype.h>

#if defined(_WIN32)
#include <windows.h>
#include <intrin.h>
#include <shellapi.h>
#include <shlobj.h>
#include <io.h>
#include <fcntl.h>
#include <winioctl.h>
#include <aclapi.h>
#include <tlhelp32.h>
#include <bcrypt.h>
#undef BitScanForward
#undef BitScanForward64
#undef BitScanReverse
#undef BitScanReverse64
#else
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <pwd.h>
#include <dirent.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <arpa/inet.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/random.h>
#include <sys/uio.h>
#include <sys/xattr.h>
#include <ftw.h>
#include <termios.h>
#include <pthread.h>
#include <dlfcn.h>
#if defined(__linux__)
#include <pty.h>
#include <shadow.h>
#include <spawn.h>
#include <sys/timerfd.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/signalfd.h>
#include <sys/inotify.h>
#include <sys/sendfile.h>
#include <sys/vfs.h>
#include <linux/close_range.h>
#include <linux/vt.h>
#include <linux/kd.h>
#include <linux/input-event-codes.h>
#include <linux/fuse.h>
#elif defined(__APPLE__)
#include <xlocale.h>
#include <mach-o/dyld.h>
#include <util.h>
#include <libproc.h>
#include <sys/sysctl.h>
#include <sys/event.h>
#include <spawn.h>
#include <crt_externs.h>
#endif
#endif

#if defined(INCLUDE_CRYPT)
#include <crypt.h>
#endif

#if defined(INCLUDE_XKBCOMMON)
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon-keysyms.h>
#endif

#if defined(INCLUDE_LIBINPUT)
#include <libinput.h>
#endif

#if defined(INCLUDE_DRM)
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <drm/drm_fourcc.h>
#endif

#if defined(INCLUDE_GBM)
#include <gbm.h>
#endif

#if defined(INCLUDE_FREETYPE)
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_TABLES_H
#include FT_LCD_FILTER_H
#endif

#if defined(INCLUDE_SPIRV_CROSS)
#include <spirv_cross_c.h>
#endif

#if defined(INCLUDE_COMPRESSION)
#ifndef ZSTD_STATIC_LINKING_ONLY
#define ZSTD_STATIC_LINKING_ONLY
#endif
#include <zstd.h>
#endif

#if defined(INCLUDE_AUDIO) && !defined(NYLA_HEADLESS)
#if defined(_WIN32)
#include <mmdeviceapi.h>
#include <audioclient.h>
#elif defined(__APPLE__)
#import <AudioToolbox/AudioToolbox.h>
#else
#include <alsa/asoundlib.h>
#endif
#endif

#if defined(INCLUDE_GAMEPADS) && !defined(NYLA_HEADLESS)
#if defined(_WIN32)
#include <xinput.h>
#elif defined(__APPLE__)
#import <GameController/GameController.h>
#else
#include <linux/input.h>
#endif
#endif

#if defined(INCLUDER_WINDOWED)
#if defined(_WIN32)
#include <dwmapi.h>
#elif defined(__APPLE__)
#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#include <CoreGraphics/CoreGraphics.h>
#include <Carbon/Carbon.h>
#include <IOKit/hidsystem/IOLLEvent.h>
#endif
#endif

#if defined(INCLUDE_RHI)
#if defined(NYLA_RHI_METAL)
#import <Metal/Metal.h>
#import <Foundation/Foundation.h>
#elif defined(NYLA_RHI_D3D12)
#include <d3d12.h>
#include <dxgi1_6.h>
#include <dwmapi.h>
#else
#define VK_NO_PROTOTYPES 1
#include <vulkan/vulkan_core.h>
#endif
#endif

#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>
#elif defined(__aarch64__)
#include <arm_neon.h>
#endif

#if defined(__APPLE__)
#undef MIN
#undef MAX
#endif

#include "commons/intrin.cc"

#include "commons/maths/maths.cc"

#if defined(INCLUDE_MATHS)
#include "commons/maths/float2.cc"
#include "commons/maths/float3.cc"
#include "commons/maths/float4.cc"
#include "commons/maths/float3x3.cc"
#include "commons/maths/float4x4.cc"
#include "commons/maths/int2.cc"
#include "commons/maths/int3.cc"
#include "commons/maths/int4.cc"
#include "commons/maths/uint2.cc"
#include "commons/maths/uint3.cc"
#include "commons/maths/uint4.cc"
#include "commons/maths/double2.cc"
#include "commons/maths/double3.cc"
#include "commons/maths/double4.cc"
#include "commons/maths/double3x3.cc"
#include "commons/maths/double4x4.cc"
#include "commons/maths/quat.cc"
#include "commons/maths/dquat.cc"
#include "commons/maths/basis.cc"
#include "commons/maths/transform.cc"
#include "commons/maths/dtransform.cc"
#include "commons/maths/geometry.cc"
#include "commons/maths/direction.cc"
#include "commons/maths/fixed.cc"
#include "commons/maths/convert.cc"
#include "commons/maths/color.cc"
#endif

#include "commons/device_profile/device_profile.cc"
#if defined(DEVICE_PROFILE_SWITCH1)
#include "commons/device_profile/device_profile_switch1.cc"
#else
#include "commons/device_profile/device_profile_host.cc"
#endif
#include "commons/mems/mems.cc"
#if defined(_WIN32)
#include "commons/mems/mems_windows.cc"
#else
#include "commons/mems/mems_posix.cc"
#endif
#include "commons/mems/mems_alloc.cc"
#if defined(_WIN32)
#include "commons/mems/mems_files_windows.cc"
#elif defined(__APPLE__)
#include "commons/mems/mems_files_macos.cc"
#include "commons/mems/mems_files_posix.cc"
#else
#include "commons/mems/mems_files_linux.cc"
#include "commons/mems/mems_files_posix.cc"
#endif
#include "commons/mems/mems_files.cc"

#include "commons/args.cc"
#if defined(_WIN32)
#include "commons/stdio_windows.cc"
#else
#include "commons/stdio_posix.cc"
#endif

#if defined(INCLUDE_THREADS)
#if defined(_WIN32)
#include "commons/threads/threads_windows.cc"
#else
#include "commons/threads/threads_linux.cc"
#endif
#include "commons/threads/threads.cc"
#endif

#if defined(INCLUDE_TIMES)
#include "commons/times/times.cc"
#if defined(_WIN32)
#include "commons/times/times_windows.cc"
#else
#include "commons/times/times_linux.cc"
#endif
#endif

#if defined(INCLUDE_PROCESS)
#if defined(__APPLE__)
#include "commons/process/process_macos.cc"
#else
#include "commons/process/process_linux.cc"
#endif
#endif

#if defined(INCLUDE_SAVES)
#include "commons/saves/saves.cc"
#if defined(_WIN32)
#include "commons/saves/saves_windows.cc"
#else
#include "commons/saves/saves_posix.cc"
#endif
#if defined(NYLA_HEADLESS)
#include "commons/saves/saves_home_headless.cc"
#elif defined(_WIN32)
#include "commons/saves/saves_home_windows.cc"
#elif defined(__APPLE__)
#include "commons/saves/saves_home_macos.cc"
#else
#include "commons/saves/saves_home_linux.cc"
#endif
#include "commons/saves/saves_slots.cc"
#endif

#if defined(INCLUDE_TABLES)
#include "commons/tables/tables.cc"
#endif

#if defined(INCLUDE_ASSETS)
#include "commons/assets/assets.cc"
#if defined(_WIN32)
#include "commons/assets/assets_windows.cc"
#else
#include "commons/assets/assets_posix.cc"
#endif
#include "commons/assets/assets_read.cc"
#endif

#if defined(INCLUDE_HASHES)
#include "commons/hashes/sha256.cc"
#endif

#if defined(INCLUDE_RANDOM)
#if defined(_WIN32)
#include "commons/random/random_windows.cc"
#elif defined(__APPLE__)
#include "commons/random/random_macos.cc"
#else
#include "commons/random/random_linux.cc"
#endif
#endif

#if defined(INCLUDE_COMPRESSION)
#include "commons/compression/compression.cc"
#endif

#if defined(INCLUDE_STB_IMAGE)
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#include "commons/stb/stb_image.h"
#endif

#if defined(INCLUDE_FONTS_PACK)
#include "commons/fonts/font_pack.cc"
#include "commons/fonts/font_file.cc"
#endif

#if defined(INCLUDE_FONTS_UNICODE)
#include "commons/fonts/unicode_width.cc"
#include "commons/fonts/unicode_text.cc"
#endif

#if defined(INCLUDE_WAYLAND_WIRE)
#include "commons/wayland/wire.cc"
#endif

#if defined(INCLUDE_WAYLAND)
#include "commons/wayland/wayland.cc"
#endif

#if defined(INCLUDE_WINS)
#include "commons/wins/wins.cc"
#if defined(NYLA_HEADLESS) && defined(_WIN32)
#include "commons/wins/wins_headless.cc"
#include "commons/wins/wins_wait_headless_windows.cc"
#elif defined(NYLA_HEADLESS)
#include "commons/wins/wins_headless.cc"
#include "commons/wins/wins_wait_headless_posix.cc"
#elif defined(_WIN32)
#include "commons/wins/wins_windows.cc"
#include "commons/wins/wins_clipboard_windows.cc"
#include "commons/wins/wins_clipboard.cc"
#elif defined(__APPLE__)
#include "commons/wins/wins_macos.cc"
#include "commons/wins/wins_clipboard_macos.cc"
#include "commons/wins/wins_clipboard.cc"
#else
#include "commons/wins/wins_xkb_linux.cc"
#include "commons/wins/wins_wayland_linux.cc"
#include "commons/wins/wins_clipboard.cc"
#endif
#include "commons/wins/wins_wait.cc"
#endif

#if defined(INCLUDE_AUDIO)
#include "commons/audio/wave.cc"
#include "commons/audio/audio.cc"
#if defined(NYLA_HEADLESS)
#include "commons/audio/audio_headless.cc"
#elif defined(_WIN32)
#include "commons/audio/audio_windows.cc"
#elif defined(__APPLE__)
#include "commons/audio/audio_macos.cc"
#else
#include "commons/audio/audio_linux.cc"
#endif
#endif

#if defined(INCLUDE_GAMEPADS)
#include "commons/gamepads/gamepads.cc"
#if defined(NYLA_HEADLESS)
#include "commons/gamepads/gamepads_headless.cc"
#elif defined(_WIN32)
#include "commons/gamepads/gamepads_windows.cc"
#elif defined(__APPLE__)
#include "commons/gamepads/gamepads_macos.cc"
#else
#include "commons/gamepads/gamepads_linux.cc"
#endif
#include "commons/gamepads/gamepads_state.cc"
#endif

#if defined(INCLUDE_RHI)
#include "commons/rhi/structs.cc"
#if defined(NYLA_RHI_METAL)
#include "commons/rhi/metal/structs.cc"
#include "commons/rhi/rhi.cc"
#include "commons/rhi/metal/rhi_metal.cc"
#include "commons/rhi/metal/rhi_metal_buffer.cc"
#include "commons/rhi/metal/rhi_metal_texture.cc"
#include "commons/rhi/metal/rhi_metal_shader.cc"
#include "commons/rhi/metal/rhi_metal_cmdlist.cc"
#include "commons/rhi/metal/rhi_metal_graphics_pipeline.cc"
#include "commons/rhi/metal/rhi_metal_compute.cc"
#include "commons/rhi/metal/rhi_metal_raytracing.cc"
#include "commons/rhi/metal/rhi_metal_frame_pass.cc"
#if defined(NYLA_HEADLESS)
#include "commons/rhi/metal/rhi_metal_frame_io_headless.cc"
#else
#include "commons/rhi/metal/rhi_metal_frame_io_windowed.cc"
#endif
#include "commons/rhi/metal/rhi_metal_bootstrap.cc"
#include "commons/rhi/metal/rhi_metal_frame_io.cc"
#elif defined(NYLA_RHI_D3D12)
#include "commons/rhi/d3d12/structs.cc"
#include "commons/rhi/rhi.cc"
#include "commons/rhi/d3d12/rhi_d3d12.cc"
#include "commons/rhi/d3d12/rhi_d3d12_cmdlist.cc"
#include "commons/rhi/d3d12/rhi_d3d12_texture.cc"
#include "commons/rhi/d3d12/rhi_d3d12_descriptor.cc"
#include "commons/rhi/d3d12/rhi_d3d12_shader.cc"
#include "commons/rhi/d3d12/rhi_d3d12_graphics_pipeline.cc"
#include "commons/rhi/d3d12/rhi_d3d12_compute.cc"
#include "commons/rhi/d3d12/rhi_d3d12_raytracing.cc"
#if !defined(NYLA_HEADLESS)
#include "commons/rhi/d3d12/rhi_d3d12_swapchain.cc"
#endif
#include "commons/rhi/d3d12/rhi_d3d12_frame_pass.cc"
#if defined(NYLA_HEADLESS)
#include "commons/rhi/d3d12/rhi_d3d12_frame_io_headless.cc"
#else
#include "commons/rhi/d3d12/rhi_d3d12_frame_io_windowed.cc"
#endif
#include "commons/rhi/d3d12/rhi_d3d12_frame_io.cc"
#include "commons/rhi/d3d12/rhi_d3d12_bootstrap.cc"
#else
#include "commons/rhi/vulkan/structs.cc"
#include "commons/rhi/rhi.cc"
#include "commons/rhi/vulkan/rhi_vulkan.cc"
#include "commons/rhi/vulkan/rhi_vulkan_buffer.cc"
#include "commons/rhi/vulkan/rhi_vulkan_cmdlist.cc"
#include "commons/rhi/vulkan/rhi_vulkan_texture.cc"
#include "commons/rhi/vulkan/rhi_vulkan_descriptor.cc"
#include "commons/rhi/vulkan/rhi_vulkan_shader.cc"
#include "commons/rhi/vulkan/rhi_vulkan_graphics_pipeline.cc"
#include "commons/rhi/vulkan/rhi_vulkan_compute.cc"
#include "commons/rhi/vulkan/rhi_vulkan_raytracing.cc"
#if !defined(NYLA_HEADLESS)
#include "commons/rhi/vulkan/rhi_vulkan_swapchain.cc"
#endif
#include "commons/rhi/vulkan/rhi_vulkan_bootstrap.cc"
#include "commons/rhi/vulkan/rhi_vulkan_frame_pass.cc"
#if defined(NYLA_HEADLESS)
#include "commons/rhi/vulkan/rhi_vulkan_frame_io_headless.cc"
#else
#include "commons/rhi/vulkan/rhi_vulkan_frame_io_windowed.cc"
#endif
#include "commons/rhi/vulkan/rhi_vulkan_frame_io.cc"
#endif
#include "commons/rhi/rhi_output.cc"
#if defined(NYLA_HEADLESS)
#define RHI_OUTPUT_SLOTS     1
#define RHI_READBACK_BUFFERS 1
#include "commons/rhi/rhi_output_headless.cc"
#else
#define RHI_OUTPUT_SLOTS     4
#define RHI_READBACK_BUFFERS 0
#include "commons/rhi/rhi_output_windowed.cc"
#endif
#include "commons/rhi/rhi_latency.cc"
#include "commons/rhi/rhi_helpers.cc"
#include "commons/rhi/rhi_texture_heap.cc"
#endif

#if defined(INCLUDE_FONTS)
#include "commons/fonts/font.cc"
#endif

#if defined(INCLUDE_UI)
#include "commons/ui/ui_font.cc"
#include "commons/ui/style.cc"
#include "commons/ui/ui.cc"
#include "commons/ui/state.cc"
#include "commons/ui/scroll.cc"
#include "commons/ui/widgets.cc"
#include "commons/ui/frame.cc"
#include "commons/ui/text_pane.cc"
alignas(4) static uint8_t UiVertexCode[] = {
#include RHI_SHADER(ui.vs.hlsl)
};

alignas(4) static uint8_t UiPixelCode[] = {
#include RHI_SHADER(ui.ps.hlsl)
};

#include "commons/ui/ui_render.cc"
#if defined(INCLUDE_FONTS)
#include "commons/ui/ui_pack_font.cc"
#endif
#endif

#if defined(INCLUDE_UI_TEXTEDIT)
#include "commons/ui/textedit/unicode.cc"
#include "commons/ui/textedit/buffer.cc"
#include "commons/ui/textedit/commands.cc"
#if defined(INCLUDER_WINDOWED) && !defined(_WIN32)
#if defined(__APPLE__)
#include "commons/ui/textedit/input_macos.cc"
#else
#include "commons/ui/textedit/input_linux.cc"
#endif
#include "commons/ui/textedit/input.cc"
#endif
#endif

#if defined(INCLUDE_METRICS)
#include "commons/metrics/metrics.cc"
#if defined(_WIN32)
#include "commons/metrics/metrics_windows.cc"
#else
#include "commons/metrics/metrics_posix.cc"
#endif
#if defined(INCLUDE_METRICS_RING)
#include "commons/metrics/metrics_ring.cc"
#if defined(_WIN32)
#include "commons/metrics/metrics_ring_windows.cc"
#else
#include "commons/metrics/metrics_ring_posix.cc"
#endif
#include "commons/metrics/metrics_ring_records.cc"
#endif
#endif

#if defined(INCLUDE_DEBUG)
#include "commons/debug/debug.cc"
#endif

#endif

#define INCLUDER_TAIL_LIBMAIN

#undef INCLUDE_MATHS
#undef INCLUDE_THREADS
#undef INCLUDE_TIMES
#undef INCLUDE_PROCESS
#undef INCLUDE_SAVES
#undef INCLUDE_TABLES
#undef INCLUDE_ASSETS
#undef INCLUDE_HASHES
#undef INCLUDE_COMPRESSION
#undef INCLUDE_STB_IMAGE
#undef INCLUDE_FONTS_PACK
#undef INCLUDE_FONTS_UNICODE
#undef INCLUDE_WAYLAND_WIRE
#undef INCLUDE_WAYLAND
#undef INCLUDE_WINS
#undef INCLUDE_AUDIO
#undef INCLUDE_GAMEPADS
#undef INCLUDE_RHI
#undef INCLUDE_FONTS
#undef INCLUDE_UI
#undef INCLUDE_UI_TEXTEDIT
#undef INCLUDE_METRICS
#undef INCLUDE_METRICS_RING
#undef INCLUDE_DEBUG
#undef INCLUDE_CRYPT
#undef INCLUDE_XKBCOMMON
#undef INCLUDE_LIBINPUT
#undef INCLUDE_DRM
#undef INCLUDE_GBM
#undef INCLUDE_FREETYPE
#undef INCLUDE_SPIRV_CROSS

#endif
