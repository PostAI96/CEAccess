#if defined(_WIN32_WCE)

/*
 * Optional CEAccess stream driver (CEA0:).
 * Hosts shared-memory OSM ring buffer (CEAccessOsmRing), shared state
 * (CEAccessSharedState), event signaling, and GDI/WMGR Paint Recorder hooks
 * gated by BootWatchdog.
 */

#include "cea/cea_ipc.h"
#include "cea/cea_pal.h"
#include "cea/cea_watchdog.h"
#include "wince_psl.h"
#include <windows.h>

static HANDLE g_ring_map = 0;
static void* g_ring_mem = 0;
static CeaRingBuffer g_ring;

static HANDLE g_state_map = 0;
static CeaSharedState* g_state = 0;
static HANDLE g_osm_event = 0;

static void EmitSimpleEvent(CeaOsmEventType type,
                            cea_u32 hwnd,
                            cea_u32 hdc,
                            const CeaRect* rect,
                            const void* payload,
                            cea_u32 payload_bytes) {
    CeaOsmEventHeader hdr;
    if (g_state == 0 || g_state->enabled == 0) {
        return;
    }
    memset(&hdr, 0, sizeof(hdr));
    hdr.type = (cea_u16)type;
    hdr.payload_bytes = payload_bytes;
    hdr.tick_ms = GetTickCount();
    hdr.hwnd = hwnd;
    hdr.hdc = hdc;
    if (rect != 0) {
        hdr.rect = *rect;
    }
    if (cea_ring_write(&g_ring, &hdr, payload) && g_osm_event != 0) {
        SetEvent(g_osm_event);
    }
}

/* Hook trampoline storage */
typedef BOOL (WINAPI *PfnExtTextOutW)(HDC, int, int, UINT, const RECT*, LPCWSTR, UINT, const INT*);
typedef BOOL (WINAPI *PfnBitBlt)(HDC, int, int, int, int, HDC, int, int, DWORD);

static PfnExtTextOutW g_orig_ext_text_out = 0;
static PfnBitBlt      g_orig_bitblt = 0;

static BOOL WINAPI Hook_ExtTextOutW(HDC hdc, int x, int y, UINT opts,
                                    const RECT* lprect, LPCWSTR str,
                                    UINT count, const INT* dx) {
    BOOL ok = g_orig_ext_text_out(hdc, x, y, opts, lprect, str, count, dx);
    if (ok && str != 0 && count > 0 && count < 1024U) {
        CeaRect r;
        if (lprect != 0) {
            r.left = lprect->left;
            r.top = lprect->top;
            r.right = lprect->right;
            r.bottom = lprect->bottom;
        } else {
            r.left = x;
            r.top = y;
            r.right = x + (cea_i32)(count * 6U);
            r.bottom = y + 14;
        }
        EmitSimpleEvent(CEA_OSM_EVT_TEXT_OUT,
                        0U,
                        (cea_u32)(size_t)hdc,
                        &r,
                        str,
                        count * (cea_u32)sizeof(cea_wch));
    }
    return ok;
}

static BOOL WINAPI Hook_BitBlt(HDC dst, int dx, int dy, int w, int h,
                               HDC src, int sx, int sy, DWORD rop) {
    BOOL ok = g_orig_bitblt(dst, dx, dy, w, h, src, sx, sy, rop);
    if (ok && g_state != 0 && g_state->enabled != 0) {
        CeaOsmEventHeader hdr;
        memset(&hdr, 0, sizeof(hdr));
        hdr.type = (cea_u16)CEA_OSM_EVT_BLIT_TRANSFER;
        hdr.tick_ms = GetTickCount();
        hdr.hdc = (cea_u32)(size_t)dst;
        hdr.aux_hdc = (cea_u32)(size_t)src;
        hdr.rect.left = dx;
        hdr.rect.top = dy;
        hdr.rect.right = dx + w;
        hdr.rect.bottom = dy + h;
        hdr.aux_pt.x = sx;
        hdr.aux_pt.y = sy;
        if (cea_ring_write(&g_ring, &hdr, 0) && g_osm_event != 0) {
            SetEvent(g_osm_event);
        }
    }
    return ok;
}

/* SH_GDI indices for WinCE 4.2/5.x (documented in wingdi/gwe public SDKs) */
static CeaPslHookEntry g_hooks[] = {
    {CEA_SH_GDI, 21U, (void*)Hook_ExtTextOutW, (void**)&g_orig_ext_text_out, CEA_FALSE},
    {CEA_SH_GDI,  3U, (void*)Hook_BitBlt,      (void**)&g_orig_bitblt,       CEA_FALSE}
};

extern "C" {

CEA_API DWORD CEA_Init(DWORD dwContext) {
    size_t ring_bytes = sizeof(CeaRingBufferHeader) + CEA_DEFAULT_RING_CAPACITY;
    cea::CeaWatchdogStore* store;
    cea::BootWatchdog* wd;
    bool enable_hooks = false;
    CEA_UNUSED(dwContext);

    g_ring_map = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE,
                                    0, (DWORD)ring_bytes, L"CEAccessOsmRing");
    if (g_ring_map != 0) {
        g_ring_mem = MapViewOfFile(g_ring_map, FILE_MAP_ALL_ACCESS, 0, 0, ring_bytes);
        if (g_ring_mem != 0) {
            cea_ring_init(&g_ring, g_ring_mem, ring_bytes);
        }
    }

    g_state_map = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE,
                                     0, sizeof(CeaSharedState), L"CEAccessSharedState");
    if (g_state_map != 0) {
        g_state = (CeaSharedState*)MapViewOfFile(g_state_map, FILE_MAP_ALL_ACCESS,
                                                 0, 0, sizeof(CeaSharedState));
        if (g_state != 0) {
            memset(g_state, 0, sizeof(CeaSharedState));
            g_state->magic = CEA_SHARED_MAGIC;
            g_state->version = CEA_PROTOCOL_VERSION;
        }
    }

    g_osm_event = CreateEventW(0, FALSE, FALSE, L"CEAccessOsmEvent");

    store = cea::cea_pal_create_watchdog_store();
    if (store != 0) {
        wd = new cea::BootWatchdog(store);
        enable_hooks = wd->OnDriverBootAttempt();
        delete wd;
        cea::cea_pal_destroy_watchdog_store(store);
    }

    if (enable_hooks && cea_psl_is_supported()) {
        cea_psl_install_hooks(g_hooks, CEA_ARRAY_COUNT(g_hooks));
        if (g_state != 0) {
            g_state->enabled = 1U;
        }
    }
    return 1UL;
}

CEA_API BOOL CEA_Deinit(DWORD hDeviceContext) {
    CEA_UNUSED(hDeviceContext);
    cea_psl_remove_hooks(g_hooks, CEA_ARRAY_COUNT(g_hooks));
    if (g_osm_event != 0) {
        CloseHandle(g_osm_event);
        g_osm_event = 0;
    }
    if (g_state != 0) {
        UnmapViewOfFile(g_state);
        g_state = 0;
    }
    if (g_state_map != 0) {
        CloseHandle(g_state_map);
        g_state_map = 0;
    }
    if (g_ring_mem != 0) {
        UnmapViewOfFile(g_ring_mem);
        g_ring_mem = 0;
    }
    if (g_ring_map != 0) {
        CloseHandle(g_ring_map);
        g_ring_map = 0;
    }
    return TRUE;
}

CEA_API DWORD CEA_Open(DWORD hDeviceContext, DWORD AccessCode, DWORD ShareMode) {
    CEA_UNUSED(AccessCode);
    CEA_UNUSED(ShareMode);
    return hDeviceContext;
}

CEA_API BOOL CEA_Close(DWORD hOpenContext) {
    CEA_UNUSED(hOpenContext);
    return TRUE;
}

CEA_API void CEA_PowerUp(DWORD hDeviceContext) {
    CEA_UNUSED(hDeviceContext);
}

CEA_API void CEA_PowerDown(DWORD hDeviceContext) {
    CEA_UNUSED(hDeviceContext);
}

CEA_API BOOL CEA_IOControl(DWORD hOpenContext,
                           DWORD dwCode,
                           PBYTE pBufIn,
                           DWORD dwLenIn,
                           PBYTE pBufOut,
                           DWORD dwLenOut,
                           PDWORD pdwActualOut) {
    CEA_UNUSED(hOpenContext);
    switch (dwCode) {
        case CEA_IOCTL_GET_VERSION:
            if (pBufOut != 0 && dwLenOut >= sizeof(cea_u32)) {
                *(cea_u32*)pBufOut = CEA_PROTOCOL_VERSION;
                if (pdwActualOut != 0) *pdwActualOut = sizeof(cea_u32);
                return TRUE;
            }
            return FALSE;

        case CEA_IOCTL_PING:
            return TRUE;

        case CEA_IOCTL_SET_ENABLED:
            if (g_state != 0 && pBufIn != 0 && dwLenIn >= sizeof(cea_u32)) {
                g_state->enabled = *(const cea_u32*)pBufIn;
                return TRUE;
            }
            return FALSE;

        case CEA_IOCTL_BEGIN_GDI_CAPTURE:
            if (g_state != 0 && pBufIn != 0 && dwLenIn >= sizeof(cea_u32)) {
                g_state->gdi_capture_hwnd = *(const cea_u32*)pBufIn;
                g_state->gdi_capture_active = 1U;
                return TRUE;
            }
            return FALSE;

        case CEA_IOCTL_END_GDI_CAPTURE:
            if (g_state != 0) {
                g_state->gdi_capture_active = 0U;
                g_state->gdi_capture_hwnd = 0U;
                return TRUE;
            }
            return FALSE;

        case CEA_IOCTL_SET_STYLUS_MODE:
            if (g_state != 0 && pBufIn != 0 && dwLenIn >= sizeof(cea_u32)) {
                g_state->stylus_mode = *(const cea_u32*)pBufIn;
                return TRUE;
            }
            return FALSE;

        default:
            return FALSE;
    }
}

} /* extern "C" */

#endif /* _WIN32_WCE */
