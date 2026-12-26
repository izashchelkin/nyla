static frontend* Frontend;

static const char* FontNames[FONT_FAMILY_COUNT] = {
    "go-mono", "jetbrains-mono", "cascadia-mono", "fira-code", "hack",
    "source-code-pro", "ibm-plex-mono", "dejavu-sans-mono", "inconsolata",
};

static const char* ScaleNames[] = {"1x", "1.5x", "2x"};
static uint32_t ScaleValues[] = {100, 150, 200};
static uint32_t ZoomValues[FONT_ZOOM_COUNT] = {50, 75, 100, 125, 150};

static win32_key Win32Keys[]{
    win32_key{Key_Escape, 0x1b, 0x01, 27, 0},
    win32_key{Key_Backspace, 0x08, 0x0e, 8, 0},
    win32_key{Key_Tab, 0x09, 0x0f, 9, 0},
    win32_key{Key_Enter, 0x0d, 0x1c, 13, 0},
    win32_key{Key_PageUp, 0x21, 0x49, 0, WIN32_ENHANCED},
    win32_key{Key_PageDown, 0x22, 0x51, 0, WIN32_ENHANCED},
    win32_key{Key_End, 0x23, 0x4f, 0, WIN32_ENHANCED},
    win32_key{Key_Home, 0x24, 0x47, 0, WIN32_ENHANCED},
    win32_key{Key_ArrowLeft, 0x25, 0x4b, 0, WIN32_ENHANCED},
    win32_key{Key_ArrowUp, 0x26, 0x48, 0, WIN32_ENHANCED},
    win32_key{Key_ArrowRight, 0x27, 0x4d, 0, WIN32_ENHANCED},
    win32_key{Key_ArrowDown, 0x28, 0x50, 0, WIN32_ENHANCED},
    win32_key{Key_Insert, 0x2d, 0x52, 0, WIN32_ENHANCED},
    win32_key{Key_Delete, 0x2e, 0x53, 0, WIN32_ENHANCED},
    win32_key{Key_F1, 0x70, 0x3b, 0, 0},
    win32_key{Key_F2, 0x71, 0x3c, 0, 0},
    win32_key{Key_F3, 0x72, 0x3d, 0, 0},
    win32_key{Key_F4, 0x73, 0x3e, 0, 0},
    win32_key{Key_F5, 0x74, 0x3f, 0, 0},
    win32_key{Key_F6, 0x75, 0x40, 0, 0},
    win32_key{Key_F7, 0x76, 0x41, 0, 0},
    win32_key{Key_F8, 0x77, 0x42, 0, 0},
    win32_key{Key_F9, 0x78, 0x43, 0, 0},
    win32_key{Key_F10, 0x79, 0x44, 0, 0},
    win32_key{Key_F11, 0x7a, 0x57, 0, 0},
    win32_key{Key_F12, 0x7b, 0x58, 0, 0},
};
