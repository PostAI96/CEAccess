#ifndef CEA_CE_HOOKS_H
#define CEA_CE_HOOKS_H

/*
 * WinCE concrete UI probes and Safe Mode polling monitor declarations.
 */

#include "cea/cea_ui.h"
#include "cea/cea_osm.h"

#if defined(_WIN32_WCE)
#include <windows.h>

namespace cea {

class WinCeWin32Probe : public CeaWin32Probe {
public:
    virtual bool QueryWindowTitle(cea_u32 hwnd_val, WString* out_title);
    virtual bool QueryControl(cea_u32 hwnd_val, CeaControlInfo* out_info);
};

class WinCeScopedGdiProbe : public CeaScopedGdiProbe {
public:
    WinCeScopedGdiProbe(HANDLE hdrv, const OsmModel* osm);
    virtual bool CaptureTextInRect(cea_u32 hwnd_val,
                                   const CeaRect& rect,
                                   std::vector<WString>* out_texts);

private:
    HANDLE hdrv_;
    const OsmModel* osm_;
};

class PollingMonitor {
public:
    explicit PollingMonitor(const UiInspector* inspector);

    bool RegisterGlobalHotkeys(HWND hwnd);
    void UnregisterGlobalHotkeys(HWND hwnd);
    bool PollOnce(WString* out_announcement, bool* out_fg_changed);

    HWND GetLastForeground() const;
    HWND GetLastFocus() const;

private:
    const UiInspector* inspector_;
    HWND last_fg_;
    HWND last_focus_;
    WString last_text_;
};

} /* namespace cea */

#endif /* _WIN32_WCE */

#endif /* CEA_CE_HOOKS_H */
