struct win_state
{
    window_config          Config;
    bool                   Opened;
    window_cursor          Cursor;
    window_clipboard_data* ClipboardData;
    NSPasteboard*          Pasteboard;
    NSAutoreleasePool*     Pool;
    NSWindow*              Window;
    CAMetalLayer*          Layer;
    id                     Delegate;
    bool                   Shown;
    bool                   FullscreenRequested;
    bool                   FullscreenRequestPending;
    bool                   FullscreenTransition;
    bool                   Quit;
    bool                   Resize;
    bool                   Repaint;
    bool                   Focused;
    bool                   Occluded;
    bool                   OccludedReported;
    bool                   ReleaseKeys;
    bool                   WakePending;
    bool                   KeysDown[KEY_COUNT];
    double                 WheelRemainder;
};
