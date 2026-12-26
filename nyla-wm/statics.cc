static wm* Wm;
static wm_metrics WmMetrics;
static kms* Kms;
static keyboard* Keyboard;
static pointer* Pointer;

static global Globals[] = {
    {"wl_compositor", 4, Object_Compositor},
    {"wl_subcompositor", 1, Object_ChildManager},
    {"wl_shm", 1, Object_Shm},
    {"xdg_wm_base", 6, Object_WmBase},
    {"zxdg_decoration_manager_v1", 1, Object_DecorationManager},
    {"org_kde_kwin_server_decoration_manager", 1, Object_KdeDecorationManager},
    {"wp_viewporter", 1, Object_Viewporter},
    {"wp_presentation", 1, Object_Presentation},
    {"zxdg_output_manager_v1", 3, Object_LogicalScreenManager},
    {"zwlr_layer_shell_v1", 1, Object_PanelManager},
    {"ext_session_lock_manager_v1", 1, Object_LockManager},
    {"wl_seat", 9, Object_Input},
    {"wl_data_device_manager", 3, Object_DataManager},
    {"zwp_primary_selection_device_manager_v1", 1, Object_PrimaryManager},
    {"zwlr_data_control_manager_v1", 2, Object_ControlManager},
    {"wl_output", 4, Object_Screen},
    {"zwp_linux_dmabuf_v1", 4, Object_Dmabuf},
    {"ext_image_copy_capture_manager_v1", 1, Object_CaptureManager},
    {"ext_output_image_capture_source_manager_v1", 1, Object_ScreenSourceManager},
    {"xdg_activation_v1", 1, Object_ActivationManager},
    {"wp_linux_drm_syncobj_manager_v1", 1, Object_SyncManager},
};

static_assert(COUNT(Globals) <= 32);

static uint8_t SelectionSourceKinds[] = {Object_DataSource, Object_PrimarySource, Object_ControlSource};
static uint8_t SelectionDeviceKinds[] = {Object_DataDevice, Object_PrimaryDevice, Object_ControlDevice};
static uint8_t SelectionOfferKinds[] = {Object_DataOffer, Object_PrimaryOffer, Object_ControlOffer};
static uint8_t SelectionOfferEvents[] = {DATA_DEVICE_DATA_OFFER, PRIMARY_DEVICE_DATA_OFFER, CONTROL_DEVICE_DATA_OFFER};
static uint8_t SelectionMimeEvents[] = {DATA_OFFER_OFFER, PRIMARY_OFFER_OFFER, CONTROL_OFFER_OFFER};
static uint8_t SelectionEvents[] = {DATA_DEVICE_SELECTION, PRIMARY_DEVICE_SELECTION, CONTROL_DEVICE_SELECTION};

static uint32_t VtKeys[] = {KEY_F1, KEY_F2, KEY_F3, KEY_F4,  KEY_F5,  KEY_F6,
                            KEY_F7, KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_F12};

alignas(4) static uint8_t WindowVertexCode[] = {
#include RHI_SHADER(window.vs.hlsl)
};

alignas(4) static uint8_t WindowPixelCode[] = {
#include RHI_SHADER(window.ps.hlsl)
};

alignas(4) static uint8_t SystemLoadVertexCode[] = {
#include RHI_SHADER(system_load.vs.hlsl)
};

alignas(4) static uint8_t SystemLoadPixelCode[] = {
#include RHI_SHADER(system_load.ps.hlsl)
};

static char CursorArrow[][13] = {
    "X           ", "XX          ", "XoX         ", "XooX        ", "XoooX       ", "XooooX      ", "XoooooX     ",
    "XooooooX    ", "XoooooooX   ", "XooooooooX  ", "XoooooooooX ", "XooooooXXXXX", "XoooXooX    ",
    "XooX XooX   ", "XoX  XooX   ", "XX    XooX  ", "X     XooX  ", "       XooX ", "       XXX  ",
};
