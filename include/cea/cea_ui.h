#ifndef CEA_UI_H
#define CEA_UI_H

/*
 * Three-tier UI inspection orchestrator:
 *   Tier 1: Direct Win32/CommCtrl control probing
 *   Tier 2: Persistent Off-Screen Model (OSM) fallback
 *   Tier 3: On-demand scoped GDI redraw capture fallback
 */

#include "cea/cea_types.h"
#include "cea/cea_string.h"
#include "cea/cea_osm.h"
#include <vector>

#ifdef __cplusplus

namespace cea {

enum CeaControlType {
    CEA_CTRL_UNKNOWN      = 0,
    CEA_CTRL_STATIC       = 1,
    CEA_CTRL_BUTTON       = 2,
    CEA_CTRL_CHECKBOX     = 3,
    CEA_CTRL_RADIOBUTTON  = 4,
    CEA_CTRL_GROUPBOX     = 5,
    CEA_CTRL_EDIT         = 6,
    CEA_CTRL_LISTBOX      = 7,
    CEA_CTRL_COMBOBOX     = 8,
    CEA_CTRL_LISTVIEW     = 9,
    CEA_CTRL_TREEVIEW     = 10,
    CEA_CTRL_TAB          = 11,
    CEA_CTRL_TOOLBAR      = 12,
    CEA_CTRL_PROGRESSBAR  = 13,
    CEA_CTRL_TRACKBAR     = 14,
    CEA_CTRL_DATETIMEPICK = 15,
    CEA_CTRL_CALENDAR     = 16,
    CEA_CTRL_MENU         = 17,
    CEA_CTRL_TASKBAR      = 18,
    CEA_CTRL_SOFTKEYS     = 19,
    CEA_CTRL_DIALOG       = 20
};

enum CeaControlState {
    CEA_STATE_NONE      = 0x0000,
    CEA_STATE_DISABLED  = 0x0001,
    CEA_STATE_CHECKED   = 0x0002,
    CEA_STATE_INDET     = 0x0004,
    CEA_STATE_SELECTED  = 0x0008,
    CEA_STATE_READONLY  = 0x0010,
    CEA_STATE_PASSWORD  = 0x0020,
    CEA_STATE_EXPANDED  = 0x0040,
    CEA_STATE_COLLAPSED = 0x0080,
    CEA_STATE_MULTILINE = 0x0100
};

struct CeaControlInfo {
    cea_u32 hwnd;
    CeaControlType type;
    cea_u32 state;       /* CeaControlState bitmask */
    WString name;        /* label / caption */
    WString value;       /* text / selected item / numeric value */
    cea_i32 item_index;  /* 0-based selected item or -1 */
    cea_i32 item_count;  /* total items or -1 */
    CeaRect bounds;      /* screen coordinates */
    cea_u32 source_tier; /* 1 = Win32, 2 = OSM, 3 = Scoped GDI */

    CeaControlInfo()
        : hwnd(0),
          type(CEA_CTRL_UNKNOWN),
          state(CEA_STATE_NONE),
          item_index(-1),
          item_count(-1),
          source_tier(0) {
        bounds.left = 0;
        bounds.top = 0;
        bounds.right = 0;
        bounds.bottom = 0;
    }
};

/* Tier 1 abstract probe */
class CeaWin32Probe {
public:
    virtual ~CeaWin32Probe() {}
    virtual bool QueryControl(cea_u32 hwnd, CeaControlInfo* out_info) = 0;
    virtual bool QueryWindowTitle(cea_u32 hwnd, WString* out_title) = 0;
};

/* Tier 3 abstract scoped GDI redraw capture probe */
class CeaScopedGdiProbe {
public:
    virtual ~CeaScopedGdiProbe() {}
    virtual bool CaptureTextInRect(cea_u32 hwnd,
                                   const CeaRect& rect,
                                   std::vector<WString>* out_texts) = 0;
};

class UiInspector {
public:
    UiInspector(CeaWin32Probe* win32_probe,
                const OsmModel* osm,
                CeaScopedGdiProbe* gdi_probe);

    bool InspectControl(cea_u32 hwnd, CeaControlInfo* out_info) const;
    WString FormatAnnouncement(const CeaControlInfo& info) const;

    static const char* ControlRoleName(CeaControlType type);

private:
    CeaWin32Probe* win32_probe_;
    const OsmModel* osm_;
    CeaScopedGdiProbe* gdi_probe_;
};

} /* namespace cea */

#endif /* __cplusplus */

#endif /* CEA_UI_H */
