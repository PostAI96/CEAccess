#if defined(_WIN32_WCE)

/*
 * Optional Keyboard proxy driver (ceaccess_keybd.dll).
 * Chains to HKLM\HARDWARE\DEVICEMAP\KEYBD\OrigDriverName.
 * Always gated by BootWatchdog; lazily attaches to CEAccessOsmRing and emits
 * CEA_OSM_EVT_KEY_EVENT frames while passing events through to GWES.
 */

#include "cea/cea_ipc.h"
#include "cea/cea_pal.h"
#include "cea/cea_watchdog.h"
#include <windows.h>
#include <string.h>

typedef BOOL (*PFN_KEYBD_EVENT_CALLBACK)(UINT, UINT);
typedef BOOL (*PfnKeybdDriverInitialize)(PFN_KEYBD_EVENT_CALLBACK);
typedef BOOL (*PfnKeybdDriverInitializeEx)(PFN_KEYBD_EVENT_CALLBACK);
typedef void (*PfnKeybdDriverInitStates)(INT, void*);
typedef BOOL (*PfnKeybdDriverGetInfo)(INT, void*);
typedef BOOL (*PfnKeybdDriverSetMode)(INT, void*);
typedef UINT (*PfnKeybdDriverMapVirtualKey)(UINT, UINT);
typedef INT  (*PfnKeybdDriverVKeyToUnicode)(UINT, UINT, UINT*, UINT*);
typedef void (*PfnKeybdDriverPowerHandler)(BOOL);

template <typename FnPtr>
static FnPtr CastProc(FARPROC raw) {
    FnPtr fn = 0;
    memcpy(&fn, &raw, sizeof(fn));
    return fn;
}

static HMODULE g_oem_dll = 0;
static PFN_KEYBD_EVENT_CALLBACK g_gwes_cb = 0;
static PfnKeybdDriverInitialize g_oem_init = 0;
static PfnKeybdDriverInitializeEx g_oem_init_ex = 0;
static PfnKeybdDriverInitStates g_oem_init_states = 0;
static PfnKeybdDriverGetInfo g_oem_get_info = 0;
static PfnKeybdDriverSetMode g_oem_set_mode = 0;
static PfnKeybdDriverMapVirtualKey g_oem_map_vk = 0;
static PfnKeybdDriverVKeyToUnicode g_oem_vk_uni = 0;
static PfnKeybdDriverPowerHandler g_oem_power = 0;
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

static BOOL LoadOemKeybdDriver(void) {
    HKEY hkey = 0;
    wchar_t name[MAX_PATH];
    DWORD type = 0;
    DWORD sz = sizeof(name);

    if (g_oem_dll != 0) {
        return TRUE;
    }

    wcscpy(name, L"keybddr.dll");
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\KEYBD",
                      0, KEY_READ, &hkey) == ERROR_SUCCESS) {
        if (RegQueryValueExW(hkey, L"OrigDriverName", 0, &type, (LPBYTE)name, &sz) != ERROR_SUCCESS) {
            wcscpy(name, L"keybddr.dll");
        }
        RegCloseKey(hkey);
    }

    g_oem_dll = LoadLibraryW(name);
    if (g_oem_dll == 0) {
        return FALSE;
    }

    g_oem_init        = CastProc<PfnKeybdDriverInitialize>(GetProcAddressW(g_oem_dll, L"KeybdDriverInitialize"));
    g_oem_init_ex     = CastProc<PfnKeybdDriverInitializeEx>(GetProcAddressW(g_oem_dll, L"KeybdDriverInitializeEx"));
    g_oem_init_states = CastProc<PfnKeybdDriverInitStates>(GetProcAddressW(g_oem_dll, L"KeybdDriverInitStates"));
    g_oem_get_info    = CastProc<PfnKeybdDriverGetInfo>(GetProcAddressW(g_oem_dll, L"KeybdDriverGetInfo"));
    g_oem_set_mode    = CastProc<PfnKeybdDriverSetMode>(GetProcAddressW(g_oem_dll, L"KeybdDriverSetMode"));
    g_oem_map_vk      = CastProc<PfnKeybdDriverMapVirtualKey>(GetProcAddressW(g_oem_dll, L"KeybdDriverMapVirtualKey"));
    g_oem_vk_uni      = CastProc<PfnKeybdDriverVKeyToUnicode>(GetProcAddressW(g_oem_dll, L"KeybdDriverVKeyToUnicode"));
    g_oem_power       = CastProc<PfnKeybdDriverPowerHandler>(GetProcAddressW(g_oem_dll, L"KeybdDriverPowerHandler"));
    return TRUE;
}

static BOOL ProxyKeybdCallback(UINT vkey, UINT flags) {
    if (g_hooks_allowed) {
        if (g_state == 0 || g_ring.hdr == 0) {
            TryAttachIpc();
        }
        if (g_state != 0 && g_state->enabled != 0 && g_ring.hdr != 0) {
            CeaOsmEventHeader hdr;
            memset(&hdr, 0, sizeof(hdr));
            hdr.type = (cea_u16)CEA_OSM_EVT_KEY_EVENT;
            hdr.tick_ms = GetTickCount();
            hdr.fg_color = (cea_u32)vkey;
            hdr.bg_color = (cea_u32)flags;
            if (cea_ring_write(&g_ring, &hdr, 0) && g_osm_event != 0) {
                SetEvent(g_osm_event);
            }
        }
    }
    if (g_gwes_cb != 0) {
        return g_gwes_cb(vkey, flags);
    }
    return FALSE;
}

extern "C" {

CEA_API BOOL KeybdDriverInitialize(PFN_KEYBD_EVENT_CALLBACK pfnCb) {
    cea::CeaWatchdogStore* store = cea::cea_pal_create_watchdog_store();
    if (store != 0) {
        cea::BootWatchdog wd(store);
        g_hooks_allowed = wd.OnDriverBootAttempt() ? TRUE : FALSE;
        cea::cea_pal_destroy_watchdog_store(store);
    }
    if (!LoadOemKeybdDriver() || g_oem_init == 0) {
        return FALSE;
    }
    g_gwes_cb = pfnCb;
    return g_oem_init(g_hooks_allowed ? ProxyKeybdCallback : pfnCb);
}

CEA_API BOOL KeybdDriverInitializeEx(PFN_KEYBD_EVENT_CALLBACK pfnCb) {
    cea::CeaWatchdogStore* store = cea::cea_pal_create_watchdog_store();
    if (store != 0) {
        cea::BootWatchdog wd(store);
        g_hooks_allowed = wd.OnDriverBootAttempt() ? TRUE : FALSE;
        cea::cea_pal_destroy_watchdog_store(store);
    }
    if (!LoadOemKeybdDriver() || g_oem_init_ex == 0) {
        return FALSE;
    }
    g_gwes_cb = pfnCb;
    return g_oem_init_ex(g_hooks_allowed ? ProxyKeybdCallback : pfnCb);
}

CEA_API void KeybdDriverInitStates(INT iKeybdId, void* pState) {
    if (g_oem_init_states != 0) g_oem_init_states(iKeybdId, pState);
}

CEA_API BOOL KeybdDriverGetInfo(INT iIndex, void* lpOutput) {
    return (g_oem_get_info != 0) ? g_oem_get_info(iIndex, lpOutput) : FALSE;
}

CEA_API BOOL KeybdDriverSetMode(INT iIndex, void* lpInput) {
    return (g_oem_set_mode != 0) ? g_oem_set_mode(iIndex, lpInput) : FALSE;
}

CEA_API UINT KeybdDriverMapVirtualKey(UINT uCode, UINT uMapType) {
    return (g_oem_map_vk != 0) ? g_oem_map_vk(uCode, uMapType) : 0;
}

CEA_API INT KeybdDriverVKeyToUnicode(UINT vkey, UINT keystate, UINT* pKeyBuf, UINT* pFlags) {
    return (g_oem_vk_uni != 0) ? g_oem_vk_uni(vkey, keystate, pKeyBuf, pFlags) : 0;
}

CEA_API void KeybdDriverPowerHandler(BOOL bOff) {
    if (g_oem_power != 0) g_oem_power(bOff);
}

} /* extern "C" */

#endif /* _WIN32_WCE */
