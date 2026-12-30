#if defined(_WIN32_WCE)

/*
 * Optional Touch Panel proxy driver (ceaccess_touch.dll).
 * Chains to the OEM driver listed in HKLM\HARDWARE\DEVICEMAP\TOUCH\OrigDriverName.
 * Always gated by BootWatchdog: if SafeLock is active, passes raw events straight
 * through to GWES untouched.
 */

#include "cea/cea_ipc.h"
#include "cea/cea_pal.h"
#include "cea/cea_watchdog.h"
#include <windows.h>

typedef BOOL (*PFN_TOUCH_EVENT_CALLBACK)(DWORD, INT, INT);
typedef BOOL (*PfnTouchPanelEnable)(PFN_TOUCH_EVENT_CALLBACK);
typedef VOID (*PfnTouchPanelDisable)(void);
typedef BOOL (*PfnTouchPanelGetDeviceCaps)(INT, LPVOID);
typedef BOOL (*PfnTouchPanelSetMode)(INT, LPVOID);
typedef void (*PfnTouchPanelPowerHandler)(BOOL);
typedef void (*PfnTouchPanelCalibrateAPoint)(INT, INT, INT*, INT*);

static HMODULE g_oem_dll = 0;
static PFN_TOUCH_EVENT_CALLBACK g_gwes_cb = 0;
static PfnTouchPanelEnable g_oem_enable = 0;
static PfnTouchPanelDisable g_oem_disable = 0;
static PfnTouchPanelGetDeviceCaps g_oem_caps = 0;
static PfnTouchPanelSetMode g_oem_set_mode = 0;
static PfnTouchPanelPowerHandler g_oem_power = 0;
static PfnTouchPanelCalibrateAPoint g_oem_cal = 0;
static BOOL g_hooks_allowed = FALSE;
static CeaSharedState* g_state = 0;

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

    g_oem_enable   = (PfnTouchPanelEnable)GetProcAddressW(g_oem_dll, L"TouchPanelEnable");
    g_oem_disable  = (PfnTouchPanelDisable)GetProcAddressW(g_oem_dll, L"TouchPanelDisable");
    g_oem_caps     = (PfnTouchPanelGetDeviceCaps)GetProcAddressW(g_oem_dll, L"TouchPanelGetDeviceCaps");
    g_oem_set_mode = (PfnTouchPanelSetMode)GetProcAddressW(g_oem_dll, L"TouchPanelSetMode");
    g_oem_power    = (PfnTouchPanelPowerHandler)GetProcAddressW(g_oem_dll, L"TouchPanelPowerHandler");
    g_oem_cal      = (PfnTouchPanelCalibrateAPoint)GetProcAddressW(g_oem_dll, L"TouchPanelCalibrateAPoint");
    return (g_oem_enable != 0);
}

static BOOL ProxyTouchCallback(DWORD flags, INT x, INT y) {
    if (g_hooks_allowed && g_state != 0 &&
        g_state->stylus_mode == CEA_STYLUS_MODE_EXPLORE) {
        /* Future: forward raw explore-mode coordinates into CEAccessOsmRing */
        CEA_UNUSED(flags);
        CEA_UNUSED(x);
        CEA_UNUSED(y);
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
