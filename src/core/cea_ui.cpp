#include "cea/cea_ui.h"

namespace cea {

UiInspector::UiInspector(CeaWin32Probe* win32_probe,
                         const OsmModel* osm,
                         CeaScopedGdiProbe* gdi_probe)
    : win32_probe_(win32_probe),
      osm_(osm),
      gdi_probe_(gdi_probe) {}

const char* UiInspector::ControlRoleName(CeaControlType type) {
    switch (type) {
        case CEA_CTRL_STATIC:       return "text";
        case CEA_CTRL_BUTTON:       return "button";
        case CEA_CTRL_CHECKBOX:     return "check box";
        case CEA_CTRL_RADIOBUTTON:  return "radio button";
        case CEA_CTRL_GROUPBOX:     return "group box";
        case CEA_CTRL_EDIT:         return "edit box";
        case CEA_CTRL_LISTBOX:      return "list box";
        case CEA_CTRL_COMBOBOX:     return "combo box";
        case CEA_CTRL_LISTVIEW:     return "list view";
        case CEA_CTRL_TREEVIEW:     return "tree view";
        case CEA_CTRL_TAB:          return "tab";
        case CEA_CTRL_TOOLBAR:      return "tool bar";
        case CEA_CTRL_PROGRESSBAR:  return "progress bar";
        case CEA_CTRL_TRACKBAR:     return "slider";
        case CEA_CTRL_DATETIMEPICK: return "date time picker";
        case CEA_CTRL_CALENDAR:     return "calendar";
        case CEA_CTRL_MENU:         return "menu";
        case CEA_CTRL_TASKBAR:      return "task bar";
        case CEA_CTRL_SOFTKEYS:     return "soft keys";
        case CEA_CTRL_DIALOG:       return "dialog";
        default:                    return "control";
    }
}

bool UiInspector::InspectControl(cea_u32 hwnd, CeaControlInfo* out_info) const {
    if (out_info == 0) {
        return false;
    }
    *out_info = CeaControlInfo();
    out_info->hwnd = hwnd;

    bool have_win32 = false;
    if (win32_probe_ != 0) {
        have_win32 = win32_probe_->QueryControl(hwnd, out_info);
    }

    if (have_win32 && (!out_info->name.empty() || !out_info->value.empty())) {
        out_info->source_tier = 1U;
        return true;
    }

    /* Tier 2: Persistent Off-Screen Model (OSM) fallback */
    if (osm_ != 0 && !cea_rect_is_empty(&out_info->bounds)) {
        WString osm_text = osm_->GetTextInRect(out_info->bounds, hwnd);
        if (osm_text.empty()) {
            osm_text = osm_->GetTextInRect(out_info->bounds, 0);
        }
        if (!osm_text.empty()) {
            out_info->name = osm_text;
            out_info->source_tier = 2U;
            return true;
        }
    }

    /* Tier 3: On-demand scoped GDI redraw capture */
    if (gdi_probe_ != 0 && !cea_rect_is_empty(&out_info->bounds)) {
        std::vector<WString> captured;
        if (gdi_probe_->CaptureTextInRect(hwnd, out_info->bounds, &captured) &&
            !captured.empty()) {
            WString joined;
            for (size_t i = 0; i < captured.size(); ++i) {
                if (i > 0) {
                    joined.push_back((cea_wch)' ');
                }
                joined.append(captured[i]);
            }
            out_info->name = joined;
            out_info->source_tier = 3U;
            return true;
        }
    }

    if (have_win32) {
        out_info->source_tier = 1U;
        return true;
    }
    return false;
}

static void AppendPart(WString& out, const WString& part) {
    if (part.empty()) {
        return;
    }
    if (!out.empty()) {
        out.push_back((cea_wch)' ');
    }
    out.append(part);
}

WString UiInspector::FormatAnnouncement(const CeaControlInfo& info) const {
    WString out;
    AppendPart(out, info.name);

    if ((info.state & CEA_STATE_PASSWORD) != 0) {
        AppendPart(out, wfrom_ascii("password"));
    } else if (!info.value.empty()) {
        AppendPart(out, info.value);
    }

    AppendPart(out, wfrom_ascii(ControlRoleName(info.type)));

    if ((info.state & CEA_STATE_CHECKED) != 0) {
        AppendPart(out, wfrom_ascii("checked"));
    } else if (info.type == CEA_CTRL_CHECKBOX || info.type == CEA_CTRL_RADIOBUTTON) {
        if ((info.state & CEA_STATE_INDET) != 0) {
            AppendPart(out, wfrom_ascii("indeterminate"));
        } else {
            AppendPart(out, wfrom_ascii("not checked"));
        }
    }

    if ((info.state & CEA_STATE_EXPANDED) != 0) {
        AppendPart(out, wfrom_ascii("expanded"));
    } else if ((info.state & CEA_STATE_COLLAPSED) != 0) {
        AppendPart(out, wfrom_ascii("collapsed"));
    }

    if ((info.state & CEA_STATE_READONLY) != 0) {
        AppendPart(out, wfrom_ascii("read only"));
    }
    if ((info.state & CEA_STATE_DISABLED) != 0) {
        AppendPart(out, wfrom_ascii("unavailable"));
    }
    if (info.item_index >= 0 && info.item_count > 0) {
        WString pos = wi32(info.item_index + 1);
        pos.append(wfrom_ascii(" of "));
        pos.append(wi32(info.item_count));
        AppendPart(out, pos);
    }

    return out;
}

} /* namespace cea */
