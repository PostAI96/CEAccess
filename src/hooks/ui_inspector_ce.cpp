#if defined(_WIN32_WCE)

/*
 * Concrete WinCE Tier-1 (Win32/CommCtrl) and Tier-3 (Scoped GDI Capture)
 * probes implementing CeaWin32Probe and CeaScopedGdiProbe.
 */

#include "cea/cea_ui.h"
#include "cea/cea_ipc.h"
#include <windows.h>
#include <commctrl.h>

namespace cea {

static CeaControlType ClassifyWindow(HWND hwnd) {
    wchar_t cls[64];
    cls[0] = 0;
    if (GetClassNameW(hwnd, cls, 64) == 0) {
        return CEA_CTRL_UNKNOWN;
    }
    LONG style = GetWindowLongW(hwnd, GWL_STYLE);

    if (cea_wicmp(cls, L"Button") == 0) {
        LONG bt = style & 0x0FL;
        if (bt == BS_CHECKBOX || bt == BS_AUTOCHECKBOX ||
            bt == BS_3STATE || bt == BS_AUTO3STATE) {
            return CEA_CTRL_CHECKBOX;
        }
        if (bt == BS_RADIOBUTTON || bt == BS_AUTORADIOBUTTON) {
            return CEA_CTRL_RADIOBUTTON;
        }
        if (bt == BS_GROUPBOX) {
            return CEA_CTRL_GROUPBOX;
        }
        return CEA_CTRL_BUTTON;
    }
    if (cea_wicmp(cls, L"Edit") == 0) return CEA_CTRL_EDIT;
    if (cea_wicmp(cls, L"Static") == 0) return CEA_CTRL_STATIC;
    if (cea_wicmp(cls, L"ListBox") == 0) return CEA_CTRL_LISTBOX;
    if (cea_wicmp(cls, L"ComboBox") == 0) return CEA_CTRL_COMBOBOX;
    if (cea_wicmp(cls, L"SysListView32") == 0) return CEA_CTRL_LISTVIEW;
    if (cea_wicmp(cls, L"SysTreeView32") == 0) return CEA_CTRL_TREEVIEW;
    if (cea_wicmp(cls, L"SysTabControl32") == 0) return CEA_CTRL_TAB;
    if (cea_wicmp(cls, L"ToolbarWindow32") == 0) return CEA_CTRL_TOOLBAR;
    if (cea_wicmp(cls, L"msctls_progress32") == 0) return CEA_CTRL_PROGRESSBAR;
    if (cea_wicmp(cls, L"msctls_trackbar32") == 0) return CEA_CTRL_TRACKBAR;
    if (cea_wicmp(cls, L"SysDateTimePick32") == 0) return CEA_CTRL_DATETIMEPICK;
    if (cea_wicmp(cls, L"SysMonthCal32") == 0) return CEA_CTRL_CALENDAR;
    if (cea_wicmp(cls, L"#32768") == 0) return CEA_CTRL_MENU;
    if (cea_wicmp(cls, L"HHTaskBar") == 0) return CEA_CTRL_TASKBAR;
    if (cea_wicmp(cls, L"Dialog") == 0) return CEA_CTRL_DIALOG;
    return CEA_CTRL_UNKNOWN;
}

class WinCeWin32Probe : public CeaWin32Probe {
public:
    virtual bool QueryWindowTitle(cea_u32 hwnd_val, WString* out_title) {
        HWND hwnd = (HWND)(size_t)hwnd_val;
        if (hwnd == 0 || out_title == 0 || !IsWindow(hwnd)) {
            return false;
        }
        wchar_t buf[512];
        int len = GetWindowTextW(hwnd, buf, 512);
        if (len > 0) {
            out_title->assign(buf, (size_t)len);
            return true;
        }
        return false;
    }

    virtual bool QueryControl(cea_u32 hwnd_val, CeaControlInfo* out_info) {
        HWND hwnd = (HWND)(size_t)hwnd_val;
        if (hwnd == 0 || out_info == 0 || !IsWindow(hwnd)) {
            return false;
        }
        out_info->hwnd = hwnd_val;
        out_info->type = ClassifyWindow(hwnd);

        RECT rc;
        if (GetWindowRect(hwnd, &rc)) {
            out_info->bounds.left = rc.left;
            out_info->bounds.top = rc.top;
            out_info->bounds.right = rc.right;
            out_info->bounds.bottom = rc.bottom;
        }

        if (!IsWindowEnabled(hwnd)) {
            out_info->state |= CEA_STATE_DISABLED;
        }

        LONG style = GetWindowLongW(hwnd, GWL_STYLE);
        wchar_t buf[512];
        buf[0] = 0;

        switch (out_info->type) {
            case CEA_CTRL_BUTTON:
            case CEA_CTRL_STATIC:
            case CEA_CTRL_GROUPBOX:
            case CEA_CTRL_DIALOG:
                if (GetWindowTextW(hwnd, buf, 512) > 0) {
                    out_info->name = buf;
                }
                break;

            case CEA_CTRL_CHECKBOX:
            case CEA_CTRL_RADIOBUTTON: {
                if (GetWindowTextW(hwnd, buf, 512) > 0) {
                    out_info->name = buf;
                }
                LRESULT chk = SendMessageW(hwnd, BM_GETCHECK, 0, 0);
                if (chk == BST_CHECKED) out_info->state |= CEA_STATE_CHECKED;
                else if (chk == BST_INDETERMINATE) out_info->state |= CEA_STATE_INDET;
                break;
            }

            case CEA_CTRL_EDIT:
                if ((style & ES_READONLY) != 0) out_info->state |= CEA_STATE_READONLY;
                if ((style & ES_MULTILINE) != 0) out_info->state |= CEA_STATE_MULTILINE;
                if ((style & ES_PASSWORD) != 0) {
                    out_info->state |= CEA_STATE_PASSWORD;
                } else if (GetWindowTextW(hwnd, buf, 512) > 0) {
                    out_info->value = buf;
                }
                break;

            case CEA_CTRL_LISTBOX: {
                LRESULT cnt = SendMessageW(hwnd, LB_GETCOUNT, 0, 0);
                LRESULT sel = SendMessageW(hwnd, LB_GETCURSEL, 0, 0);
                out_info->item_count = (cea_i32)cnt;
                out_info->item_index = (cea_i32)sel;
                if (sel != LB_ERR && SendMessageW(hwnd, LB_GETTEXT, (WPARAM)sel, (LPARAM)buf) != LB_ERR) {
                    out_info->value = buf;
                }
                break;
            }

            case CEA_CTRL_COMBOBOX: {
                LRESULT cnt = SendMessageW(hwnd, CB_GETCOUNT, 0, 0);
                LRESULT sel = SendMessageW(hwnd, CB_GETCURSEL, 0, 0);
                out_info->item_count = (cea_i32)cnt;
                out_info->item_index = (cea_i32)sel;
                if (sel != CB_ERR && SendMessageW(hwnd, CB_GETLBTEXT, (WPARAM)sel, (LPARAM)buf) != CB_ERR) {
                    out_info->value = buf;
                }
                break;
            }

            case CEA_CTRL_PROGRESSBAR: {
                LRESULT pos = SendMessageW(hwnd, PBM_GETPOS, 0, 0);
                out_info->value = wi32((cea_i32)pos);
                break;
            }

            case CEA_CTRL_TRACKBAR: {
                LRESULT pos = SendMessageW(hwnd, TBM_GETPOS, 0, 0);
                out_info->value = wi32((cea_i32)pos);
                break;
            }

            case CEA_CTRL_LISTVIEW: {
                LRESULT cnt = SendMessageW(hwnd, LVM_GETITEMCOUNT, 0, 0);
                LRESULT sel = SendMessageW(hwnd, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
                out_info->item_count = (cea_i32)cnt;
                out_info->item_index = (cea_i32)sel;
                break;
            }

            case CEA_CTRL_TAB: {
                LRESULT cnt = SendMessageW(hwnd, TCM_GETITEMCOUNT, 0, 0);
                LRESULT sel = SendMessageW(hwnd, TCM_GETCURSEL, 0, 0);
                out_info->item_count = (cea_i32)cnt;
                out_info->item_index = (cea_i32)sel;
                break;
            }

            case CEA_CTRL_TOOLBAR: {
                LRESULT cnt = SendMessageW(hwnd, TB_BUTTONCOUNT, 0, 0);
                out_info->item_count = (cea_i32)cnt;
                break;
            }

            default:
                if (GetWindowTextW(hwnd, buf, 512) > 0) {
                    out_info->name = buf;
                }
                break;
        }
        return true;
    }
};

class WinCeScopedGdiProbe : public CeaScopedGdiProbe {
public:
    explicit WinCeScopedGdiProbe(HANDLE hdrv, const OsmModel* osm)
        : hdrv_(hdrv), osm_(osm) {}

    virtual bool CaptureTextInRect(cea_u32 hwnd_val,
                                   const CeaRect& rect,
                                   std::vector<WString>* out_texts) {
        if (hdrv_ == INVALID_HANDLE_VALUE || hdrv_ == 0 || out_texts == 0) {
            return false;
        }
        HWND hwnd = (HWND)(size_t)hwnd_val;
        if (hwnd == 0 || !IsWindow(hwnd)) {
            return false;
        }

        DWORD dummy = 0;
        DeviceIoControl(hdrv_, CEA_IOCTL_BEGIN_GDI_CAPTURE,
                        &hwnd_val, sizeof(hwnd_val), 0, 0, &dummy, 0);

        RECT rc;
        rc.left = rect.left;
        rc.top = rect.top;
        rc.right = rect.right;
        rc.bottom = rect.bottom;
        InvalidateRect(hwnd, &rc, TRUE);
        UpdateWindow(hwnd);

        DeviceIoControl(hdrv_, CEA_IOCTL_END_GDI_CAPTURE,
                        0, 0, 0, 0, &dummy, 0);

        if (osm_ != 0) {
            WString t = osm_->GetTextInRect(rect, hwnd_val);
            if (!t.empty()) {
                out_texts->push_back(t);
                return true;
            }
        }
        return false;
    }

private:
    HANDLE hdrv_;
    const OsmModel* osm_;
};

} /* namespace cea */

#endif /* _WIN32_WCE */
