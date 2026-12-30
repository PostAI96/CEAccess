#if defined(_WIN32_WCE)

#include "ce_hooks.h"

namespace cea {

PollingMonitor::PollingMonitor(const UiInspector* inspector)
    : inspector_(inspector),
      last_fg_(0),
      last_focus_(0),
      last_text_() {}

bool PollingMonitor::RegisterGlobalHotkeys(HWND hwnd) {
    bool ok = true;
    /* Win+F1..F8 global shortcuts (zero hooks required) */
    ok = ok && (RegisterHotKey(hwnd, 1, MOD_WIN, VK_F1) != 0); /* Read Focus */
    ok = ok && (RegisterHotKey(hwnd, 2, MOD_WIN, VK_F2) != 0); /* Read Title */
    ok = ok && (RegisterHotKey(hwnd, 3, MOD_WIN, VK_F3) != 0); /* Read Screen */
    ok = ok && (RegisterHotKey(hwnd, 4, MOD_WIN, VK_F4) != 0); /* Stop Speech */
    RegisterHotKey(hwnd, 5, MOD_WIN, VK_F5);                   /* Read Time */
    RegisterHotKey(hwnd, 6, MOD_WIN, VK_F6);                   /* Read Status */
    RegisterHotKey(hwnd, 7, MOD_WIN, VK_F7);                   /* Repeat Last */
    RegisterHotKey(hwnd, 8, MOD_WIN, VK_F8);                   /* Review Toggle */
    return ok;
}

void PollingMonitor::UnregisterGlobalHotkeys(HWND hwnd) {
    for (int id = 1; id <= 8; ++id) {
        UnregisterHotKey(hwnd, id);
    }
}

bool PollingMonitor::PollOnce(WString* out_announcement, bool* out_fg_changed) {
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

HWND PollingMonitor::GetLastForeground() const {
    return last_fg_;
}

HWND PollingMonitor::GetLastFocus() const {
    return last_focus_;
}

} /* namespace cea */

#endif /* _WIN32_WCE */
