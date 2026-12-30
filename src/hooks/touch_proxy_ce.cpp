#if defined(_WIN32_WCE)

/*
 * Optional Touch Panel proxy driver (ceaccess_touch.dll).
 * Chains to HKLM\HARDWARE\DEVICEMAP\TOUCH\OrigDriverName.
 * Always gated by BootWatchdog; lazily attaches to CEAccessOsmRing and emits
 * CEA_OSM_EVT_TOUCH_EVENT when stylus explore mode is active.
 */

#include "cea/cea_ipc.h"
#include "cea/cea_pal.h"
#include "cea/cea_watchdog.h"
#include <windows.h>
#include <string.h>

typedef BOOL (*PFN_TOUCH_EVENT_CALLBACK)(DWORD, INT, INT);
typedef BOOL (*PfnTouchPanelEnable)(PFN_TOUCH_EVENT_CALLBACK);
typedef VOID (*PfnTouchPanelDisable)(void);
typedef BOOL (*PfnTouchPanelGetDeviceCaps)(INT, LPVOID);
typedef BOOL (*PfnTouchPanelSetMode)(INT, LPVOID);
typedef void (*PfnTouchPanelPowerHandler)(BOOL);
typedef void (*PfnTouchPanelCalibrateAPoint)(INT, INT, INT*, INT*);

template <typename FnPtr>
static FnPtr CastProc(FARPROC raw) {
    FnPtr fn = 0;
    memcpy(&fn, &raw, sizeof(fn));
    return fn;
}

static HMODULE g_oem_dll = 0;
static PFN_TOUCH_EVENT_CALLBACK g_gwes_cb = 0;
static PfnTouchPanelEnable g_oem_enable = 0;
static PfnTouchPanelDisable g_oem_disable = 0;
static PfnTouchPanelGetDeviceCaps g_oem_caps = 0;
static PfnTouchPanelSetMode g_oem_set_mode = 0;
static PfnTouchPanelPowerHandler g_oem_power = 0;
static PfnTouchPanelCalibrateAPoint g_oem_cal = 0;
static BOOL g_hooks_allowed = FALSE;

static HANDLE g_ring_map = 0;
static void* g_ring_mem = 0;
static CeaRingBuffer g_ring;
static HANDLE g_state_map = 0;
static CeaSharedState* g_state = 0;
static HANDLE g_osm_event = 0;

static void TryAttachIpc(void) {
    if (g_state == 0 && g_state_map == 0) {
        g_state_map = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE,
                                         0, sizeof(CeaSharedState), L"CEAccessSharedState");
        if (g_state_map != 0) {
            if (GetLastError() == ERROR_ALREADY_EXISTS) {
                g_state = (CeaSharedState*)MapViewOfFile(g_state_map, FILE_MAP_ALL_ACCESS,
                                                         0, 0, sizeof(CeaSharedState));
            } else {
                CloseHandle(g_state_map);
                g_state_map = 0;
            }
        }
    }
    if (g_ring.hdr == 0 && g_ring_map == 0) {
        size_t ring_bytes = sizeof(CeaRingBufferHeader) + CEA_DEFAULT_RING_CAPACITY;
        g_ring_map = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE,
                                        0, (DWORD)ring_bytes, L"CEAccessOsmRing");
        if (g_ring_map != 0) {
            if (GetLastError() == ERROR_ALREADY_EXISTS) {
                g_ring_mem = MapViewOfFile(g_ring_map, FILE_MAP_ALL_ACCESS, 0, 0, ring_bytes);
                if (g_ring_mem != 0) {
                    cea_ring_attach(&g_ring, g_ring_mem, ring_bytes);
                }
            } else {
                CloseHandle(g_ring_map);
                g_ring_map = 0;
            }
        }
    }
    if (g_osm_event == 0) {
        g_osm_event = CreateEventW(0, FALSE, FALSE, L"CEAccessOsmEvent");
    }
}

static BOOL LoadOemTouchDriver(void) {
    HKEY hkey = 0;
    wchar_t name[MAX_PATH];
    DWORD type = 0;
    DWORD sz = sizeof(name);

    if (g_oem_dll != 0) {
        return TRUE;
    }

    wcscpy(name, L"touch.dll");
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\TOUCH",
                      0, KEY_READ, &hkey) == ERROR_SUCCESS) {
        if (RegQueryValueExW(hkey, L"OrigDriverName", 0, &type, (LPBYTE)name, &sz) != ERROR_SUCCESS) {
            wcscpy(name, L"touch.dll");
        }
        RegCloseKey(hkey);
    }

    g_oem_dll = LoadLibraryW(name);
    if (g_oem_dll == 0) {
        return FALSE;
    }

    g_oem_enable   = CastProc<PfnTouchPanelEnable>(GetProcAddressW(g_oem_dll, L"TouchPanelEnable"));
    g_oem_disable  = CastProc<PfnTouchPanelDisable>(GetProcAddressW(g_oem_dll, L"TouchPanelDisable"));
    g_oem_caps     = CastProc<PfnTouchPanelGetDeviceCaps>(GetProcAddressW(g_oem_dll, L"TouchPanelGetDeviceCaps"));
    g_oem_set_mode = CastProc<PfnTouchPanelSetMode>(GetProcAddressW(g_oem_dll, L"TouchPanelSetMode"));
    g_oem_power    = CastProc<PfnTouchPanelPowerHandler>(GetProcAddressW(g_oem_dll, L"TouchPanelPowerHandler"));
    g_oem_cal      = CastProc<PfnTouchPanelCalibrateAPoint>(GetProcAddressW(g_oem_dll, L"TouchPanelCalibrateAPoint"));
    return (g_oem_enable != 0);
}

static BOOL ProxyTouchCallback(DWORD flags, INT x, INT y) {
    if (g_hooks_allowed) {
        if (g_state == 0 || g_ring.hdr == 0) {
            TryAttachIpc();
        }
        if (g_state != 0 && g_state->enabled != 0 &&
            g_state->stylus_mode == CEA_STYLUS_MODE_EXPLORE &&
            g_ring.hdr != 0) {
            CeaOsmEventHeader hdr;
            memset(&hdr, 0, sizeof(hdr));
            hdr.type = (cea_u16)CEA_OSM_EVT_TOUCH_EVENT;
            hdr.tick_ms = GetTickCount();
            hdr.aux_pt.x = x;
            hdr.aux_pt.y = y;
            hdr.fg_color = (cea_u32)flags;
            if (cea_ring_write(&g_ring, &hdr, 0) && g_osm_event != 0) {
                SetEvent(g_osm_event);
            }
            return TRUE; /* consume event in explore mode */
        }
    }
    if (g_gwes_cb != 0) {
        return g_gwes_cb(flags, x, y);
    }
    return FALSE;
}

extern "C" {

CEA_API BOOL TouchPanelEnable(PFN_TOUCH_EVENT_CALLBACK pfnCallback) {
    cea::CeaWatchdogStore* store = cea::cea_pal_create_watchdog_store();
    if (store != 0) {
        cea::BootWatchdog wd(store);
        g_hooks_allowed = wd.OnDriverBootAttempt() ? TRUE : FALSE;
        cea::cea_pal_destroy_watchdog_store(store);
    }
    if (!LoadOemTouchDriver()) {
        return FALSE;
    }
    g_gwes_cb = pfnCallback;
    return g_oem_enable(g_hooks_allowed ? ProxyTouchCallback : pfnCallback);
}

CEA_API VOID TouchPanelDisable(void) {
    if (g_oem_disable != 0) {
        g_oem_disable();
    }
}

CEA_API BOOL TouchPanelGetDeviceCaps(INT iIndex, LPVOID lpOutput) {
    return (g_oem_caps != 0) ? g_oem_caps(iIndex, lpOutput) : FALSE;
}

CEA_API BOOL TouchPanelSetMode(INT iIndex, LPVOID lpInput) {
    return (g_oem_set_mode != 0) ? g_oem_set_mode(iIndex, lpInput) : FALSE;
}

CEA_API void TouchPanelPowerHandler(BOOL bOff) {
    if (g_oem_power != 0) {
        g_oem_power(bOff);
    }
}

CEA_API void TouchPanelCalibrateAPoint(INT UncalX, INT UncalY, INT* pCalX, INT* pCalY) {
    if (g_oem_cal != 0) {
        g_oem_cal(UncalX, UncalY, pCalX, pCalY);
    }
}

} /* extern "C" */

#endif /* _WIN32_WCE */
