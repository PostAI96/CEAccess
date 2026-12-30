#if defined(_WIN32_WCE)

/*
 * Zero-hook Safe User-Mode Polling Monitor.
 * Works on ALL Windows CE 4.2 - 7.0 and Windows Mobile 2003 - 6.5 devices
 * without installing any proxy drivers or kernel patches.
 */

#include "cea/cea_types.h"
#include "cea/cea_string.h"
#include "cea/cea_ui.h"
#include <windows.h>

namespace cea {

class PollingMonitor {
public:
    explicit PollingMonitor(const UiInspector* inspector)
        : inspector_(inspector),
          last_fg_(0),
          last_focus_(0),
          last_text_() {}

    bool RegisterGlobalHotkeys(HWND hwnd) {
        bool ok = true;
        ok = ok && (RegisterHotKey(hwnd, 1, MOD_WIN, VK_F1) != 0);
        ok = ok && (RegisterHotKey(hwnd, 2, MOD_WIN, VK_F2) != 0);
        ok = ok && (RegisterHotKey(hwnd, 3, MOD_WIN, VK_F3) != 0);
        ok = ok && (RegisterHotKey(hwnd, 4, MOD_WIN, VK_F4) != 0);
        return ok;
    }

    void UnregisterGlobalHotkeys(HWND hwnd) {
        UnregisterHotKey(hwnd, 1);
        UnregisterHotKey(hwnd, 2);
        UnregisterHotKey(hwnd, 3);
        UnregisterHotKey(hwnd, 4);
    }

    bool PollOnce(WString* out_announcement, bool* out_fg_changed) {
        HWND fg = GetForegroundWindow();
        HWND focus = GetFocus();
        if (focus == 0) {
            focus = fg;
        }
        bool fg_changed = (fg != last_fg_);
        if (out_fg_changed != 0) {
            *out_fg_changed = fg_changed;
        }

        if (fg_changed) {
            last_fg_ = fg;
        }

        if (focus == 0 || inspector_ == 0) {
            return false;
        }

        CeaControlInfo info;
        if (!inspector_->InspectControl((cea_u32)(size_t)focus, &info)) {
            return false;
        }

        WString spoken = inspector_->FormatAnnouncement(info);
        if (fg_changed || focus != last_focus_ || spoken != last_text_) {
            last_focus_ = focus;
            last_text_ = spoken;
            if (out_announcement != 0) {
                *out_announcement = spoken;
            }
            return !spoken.empty();
        }
        return false;
    }

private:
    const UiInspector* inspector_;
    HWND last_fg_;
    HWND last_focus_;
    WString last_text_;
};

} /* namespace cea */

#endif /* _WIN32_WCE */
