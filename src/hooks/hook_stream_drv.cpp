#if defined(_WIN32_WCE)

/*
 * Optional CEAccess stream driver (CEA0:).
 * Hosts CEAccessOsmRing, CEAccessSharedState, CEAccessOsmEvent, a 256-slot
 * HDC->{HWND, is_memory} tracking table, and WinCE 4.2/5.x SH_GDI / SH_WMGR
 * Paint Recorder hooks gated by BootWatchdog.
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

/* Recursion guard so hooks never re-enter themselves */
static LONG g_in_hook = 0;

/* Fixed 256-slot HDC tracking table */
enum { CEA_MAX_HDC_SLOTS = 256 };
struct HdcTrackEntry {
    HDC  hdc;
    HWND hwnd;
    BOOL is_memory;
    BOOL in_use;
};
static HdcTrackEntry g_hdc_table[CEA_MAX_HDC_SLOTS];
static CRITICAL_SECTION g_hdc_cs;
static BOOL g_hdc_cs_init = FALSE;

static void TrackHdc(HDC hdc, HWND hwnd, BOOL is_memory) {
    if (!g_hdc_cs_init || hdc == 0) return;
    EnterCriticalSection(&g_hdc_cs);
    int free_idx = -1;
    for (int i = 0; i < CEA_MAX_HDC_SLOTS; ++i) {
        if (g_hdc_table[i].in_use && g_hdc_table[i].hdc == hdc) {
            g_hdc_table[i].hwnd = hwnd;
            g_hdc_table[i].is_memory = is_memory;
            LeaveCriticalSection(&g_hdc_cs);
            return;
        }
        if (!g_hdc_table[i].in_use && free_idx < 0) {
            free_idx = i;
        }
    }
    if (free_idx >= 0) {
        g_hdc_table[free_idx].hdc = hdc;
        g_hdc_table[free_idx].hwnd = hwnd;
        g_hdc_table[free_idx].is_memory = is_memory;
        g_hdc_table[free_idx].in_use = TRUE;
    }
    LeaveCriticalSection(&g_hdc_cs);
}

static HWND LookupHdcHwnd(HDC hdc) {
    HWND hwnd = 0;
    if (!g_hdc_cs_init || hdc == 0) return 0;
    EnterCriticalSection(&g_hdc_cs);
    for (int i = 0; i < CEA_MAX_HDC_SLOTS; ++i) {
        if (g_hdc_table[i].in_use && g_hdc_table[i].hdc == hdc) {
            hwnd = g_hdc_table[i].hwnd;
            break;
        }
    }
    LeaveCriticalSection(&g_hdc_cs);
    return hwnd;
}

static void UntrackHdc(HDC hdc) {
    if (!g_hdc_cs_init || hdc == 0) return;
    EnterCriticalSection(&g_hdc_cs);
    for (int i = 0; i < CEA_MAX_HDC_SLOTS; ++i) {
        if (g_hdc_table[i].in_use && g_hdc_table[i].hdc == hdc) {
            g_hdc_table[i].in_use = FALSE;
            g_hdc_table[i].hdc = 0;
            g_hdc_table[i].hwnd = 0;
            break;
        }
    }
    LeaveCriticalSection(&g_hdc_cs);
}

static void EmitEvent(CeaOsmEventType type,
                      cea_u16 flags,
                      cea_u32 hwnd,
                      cea_u32 hdc,
                      cea_u32 aux_hdc,
                      const CeaRect* rect,
                      const CeaPoint* aux_pt,
                      const void* payload,
                      cea_u32 payload_bytes) {
    CeaOsmEventHeader hdr;
    if (g_state == 0 || g_state->enabled == 0) {
        return;
    }
    memset(&hdr, 0, sizeof(hdr));
    hdr.type = (cea_u16)type;
    hdr.flags = flags;
    hdr.payload_bytes = payload_bytes;
    hdr.tick_ms = GetTickCount();
    hdr.hwnd = hwnd;
    hdr.hdc = hdc;
    hdr.aux_hdc = aux_hdc;
    if (rect != 0) hdr.rect = *rect;
    if (aux_pt != 0) hdr.aux_pt = *aux_pt;
    if (cea_ring_write(&g_ring, &hdr, payload) && g_osm_event != 0) {
        SetEvent(g_osm_event);
    }
}

/* Hook typedefs & original pointers */
typedef BOOL (WINAPI *PfnExtTextOutW)(HDC, int, int, UINT, const RECT*, LPCWSTR, UINT, const INT*);
typedef int  (WINAPI *PfnDrawTextW)(HDC, LPCWSTR, int, RECT*, UINT);
typedef BOOL (WINAPI *PfnBitBlt)(HDC, int, int, int, int, HDC, int, int, DWORD);
typedef BOOL (WINAPI *PfnStretchBlt)(HDC, int, int, int, int, HDC, int, int, int, int, DWORD);
typedef int  (WINAPI *PfnFillRect)(HDC, const RECT*, HBRUSH);
typedef HDC  (WINAPI *PfnCreateCompatibleDC)(HDC);
typedef BOOL (WINAPI *PfnDeleteDC)(HDC);
typedef HDC  (WINAPI *PfnGetDC)(HWND);
typedef int  (WINAPI *PfnReleaseDC)(HWND, HDC);
typedef HDC  (WINAPI *PfnBeginPaint)(HWND, LPPAINTSTRUCT);
typedef BOOL (WINAPI *PfnEndPaint)(HWND, const PAINTSTRUCT*);
typedef BOOL (WINAPI *PfnSetCaretPos)(int, int);

static PfnExtTextOutW        g_orig_ext_text_out = 0;
static PfnDrawTextW          g_orig_draw_text = 0;
static PfnBitBlt             g_orig_bitblt = 0;
static PfnStretchBlt         g_orig_stretchblt = 0;
static PfnFillRect           g_orig_fill_rect = 0;
static PfnCreateCompatibleDC g_orig_create_compat_dc = 0;
static PfnDeleteDC           g_orig_delete_dc = 0;
static PfnGetDC              g_orig_get_dc = 0;
static PfnReleaseDC          g_orig_release_dc = 0;
static PfnBeginPaint         g_orig_begin_paint = 0;
static PfnEndPaint           g_orig_end_paint = 0;
static PfnSetCaretPos        g_orig_set_caret_pos = 0;

static BOOL WINAPI Hook_ExtTextOutW(HDC hdc, int x, int y, UINT opts,
                                    const RECT* lprect, LPCWSTR str,
                                    UINT count, const INT* dx) {
    BOOL ok = g_orig_ext_text_out(hdc, x, y, opts, lprect, str, count, dx);
    if (ok && str != 0 && count > 0 && count < 1024U && InterlockedIncrement(&g_in_hook) == 1) {
        CeaRect r;
        if (lprect != 0) {
            r.left = lprect->left; r.top = lprect->top;
            r.right = lprect->right; r.bottom = lprect->bottom;
        } else {
            r.left = x; r.top = y;
            r.right = x + (cea_i32)(count * 6U); r.bottom = y + 14;
        }
        HWND hwnd = LookupHdcHwnd(hdc);
        EmitEvent(CEA_OSM_EVT_TEXT_OUT, 0, (cea_u32)(size_t)hwnd, (cea_u32)(size_t)hdc, 0,
                  &r, 0, str, count * (cea_u32)sizeof(cea_wch));
    }
    if (g_in_hook > 0) InterlockedDecrement(&g_in_hook);
    return ok;
}

static int WINAPI Hook_DrawTextW(HDC hdc, LPCWSTR str, int count, RECT* lprc, UINT fmt) {
    int res = g_orig_draw_text(hdc, str, count, lprc, fmt);
    if (res > 0 && str != 0 && lprc != 0 && (fmt & DT_CALCRECT) == 0 &&
        InterlockedIncrement(&g_in_hook) == 1) {
        size_t len = (count < 0) ? wcslen(str) : (size_t)count;
        if (len > 0 && len < 1024U) {
            CeaRect r = {lprc->left, lprc->top, lprc->right, lprc->bottom};
            HWND hwnd = LookupHdcHwnd(hdc);
            EmitEvent(CEA_OSM_EVT_TEXT_OUT, 0, (cea_u32)(size_t)hwnd, (cea_u32)(size_t)hdc, 0,
                      &r, 0, str, (cea_u32)(len * sizeof(cea_wch)));
        }
    }
    if (g_in_hook > 0) InterlockedDecrement(&g_in_hook);
    return res;
}

static BOOL WINAPI Hook_BitBlt(HDC dst, int dx, int dy, int w, int h,
                               HDC src, int sx, int sy, DWORD rop) {
    BOOL ok = g_orig_bitblt(dst, dx, dy, w, h, src, sx, sy, rop);
    if (ok && InterlockedIncrement(&g_in_hook) == 1) {
        CeaRect r = {dx, dy, dx + w, dy + h};
        CeaPoint sp = {sx, sy};
        HWND hwnd = LookupHdcHwnd(dst);
        EmitEvent(CEA_OSM_EVT_BLIT_TRANSFER, 0, (cea_u32)(size_t)hwnd,
                  (cea_u32)(size_t)dst, (cea_u32)(size_t)src, &r, &sp, 0, 0);
    }
    if (g_in_hook > 0) InterlockedDecrement(&g_in_hook);
    return ok;
}

static BOOL WINAPI Hook_StretchBlt(HDC dst, int dx, int dy, int dw, int dh,
                                   HDC src, int sx, int sy, int sw, int sh, DWORD rop) {
    CEA_UNUSED(sw);
    CEA_UNUSED(sh);
    BOOL ok = g_orig_stretchblt(dst, dx, dy, dw, dh, src, sx, sy, sw, sh, rop);
    if (ok && InterlockedIncrement(&g_in_hook) == 1) {
        CeaRect r = {dx, dy, dx + dw, dy + dh};
        CeaPoint sp = {sx, sy};
        HWND hwnd = LookupHdcHwnd(dst);
        EmitEvent(CEA_OSM_EVT_BLIT_TRANSFER, 1, (cea_u32)(size_t)hwnd,
                  (cea_u32)(size_t)dst, (cea_u32)(size_t)src, &r, &sp, 0, 0);
    }
    if (g_in_hook > 0) InterlockedDecrement(&g_in_hook);
    return ok;
}

static int WINAPI Hook_FillRect(HDC hdc, const RECT* lprc, HBRUSH hbr) {
    int res = g_orig_fill_rect(hdc, lprc, hbr);
    if (res != 0 && lprc != 0 && InterlockedIncrement(&g_in_hook) == 1) {
        CeaRect r = {lprc->left, lprc->top, lprc->right, lprc->bottom};
        HWND hwnd = LookupHdcHwnd(hdc);
        EmitEvent(CEA_OSM_EVT_CLEAR_RECT, 0, (cea_u32)(size_t)hwnd,
                  (cea_u32)(size_t)hdc, 0, &r, 0, 0, 0);
    }
    if (g_in_hook > 0) InterlockedDecrement(&g_in_hook);
    return res;
}

static HDC WINAPI Hook_CreateCompatibleDC(HDC hdc) {
    HDC res = g_orig_create_compat_dc(hdc);
    if (res != 0 && InterlockedIncrement(&g_in_hook) == 1) {
        TrackHdc(res, 0, TRUE);
        EmitEvent(CEA_OSM_EVT_DC_CREATE, 1, 0, (cea_u32)(size_t)res, 0, 0, 0, 0, 0);
    }
    if (g_in_hook > 0) InterlockedDecrement(&g_in_hook);
    return res;
}

static BOOL WINAPI Hook_DeleteDC(HDC hdc) {
    BOOL ok = g_orig_delete_dc(hdc);
    if (ok && InterlockedIncrement(&g_in_hook) == 1) {
        UntrackHdc(hdc);
        EmitEvent(CEA_OSM_EVT_DC_DELETE, 0, 0, (cea_u32)(size_t)hdc, 0, 0, 0, 0, 0);
    }
    if (g_in_hook > 0) InterlockedDecrement(&g_in_hook);
    return ok;
}

static HDC WINAPI Hook_GetDC(HWND hwnd) {
    HDC res = g_orig_get_dc(hwnd);
    if (res != 0) {
        TrackHdc(res, hwnd, FALSE);
    }
    return res;
}

static int WINAPI Hook_ReleaseDC(HWND hwnd, HDC hdc) {
    UntrackHdc(hdc);
    return g_orig_release_dc(hwnd, hdc);
}

static HDC WINAPI Hook_BeginPaint(HWND hwnd, LPPAINTSTRUCT lpPaint) {
    HDC res = g_orig_begin_paint(hwnd, lpPaint);
    if (res != 0) {
        TrackHdc(res, hwnd, FALSE);
    }
    return res;
}

static BOOL WINAPI Hook_EndPaint(HWND hwnd, const PAINTSTRUCT* lpPaint) {
    if (lpPaint != 0) {
        UntrackHdc(lpPaint->hdc);
    }
    return g_orig_end_paint(hwnd, lpPaint);
}

static BOOL WINAPI Hook_SetCaretPos(int x, int y) {
    BOOL ok = g_orig_set_caret_pos(x, y);
    if (ok && g_state != 0) {
        g_state->caret_x = (cea_u32)x;
        g_state->caret_y = (cea_u32)y;
        if (InterlockedIncrement(&g_in_hook) == 1) {
            CeaPoint pt = {x, y};
            EmitEvent(CEA_OSM_EVT_CARET_MOVE, 0, g_state->focus_hwnd, 0, 0, 0, &pt, 0, 0);
        }
        if (g_in_hook > 0) InterlockedDecrement(&g_in_hook);
    }
    return ok;
}

/* WinCE 4.2 / 5.x SH_GDI and SH_WMGR API indices */
static CeaPslHookEntry g_hooks[] = {
    {CEA_SH_GDI,   21U, (void*)Hook_ExtTextOutW,        (void**)&g_orig_ext_text_out,     CEA_FALSE},
    {CEA_SH_GDI,   16U, (void*)Hook_DrawTextW,          (void**)&g_orig_draw_text,        CEA_FALSE},
    {CEA_SH_GDI,    3U, (void*)Hook_BitBlt,             (void**)&g_orig_bitblt,           CEA_FALSE},
    {CEA_SH_GDI,   59U, (void*)Hook_StretchBlt,         (void**)&g_orig_stretchblt,       CEA_FALSE},
    {CEA_SH_GDI,   22U, (void*)Hook_FillRect,           (void**)&g_orig_fill_rect,        CEA_FALSE},
    {CEA_SH_GDI,    5U, (void*)Hook_CreateCompatibleDC, (void**)&g_orig_create_compat_dc, CEA_FALSE},
    {CEA_SH_GDI,   12U, (void*)Hook_DeleteDC,           (void**)&g_orig_delete_dc,        CEA_FALSE},
    {CEA_SH_WMGR,  40U, (void*)Hook_GetDC,              (void**)&g_orig_get_dc,           CEA_FALSE},
    {CEA_SH_WMGR,  41U, (void*)Hook_ReleaseDC,          (void**)&g_orig_release_dc,       CEA_FALSE},
    {CEA_SH_WMGR,  38U, (void*)Hook_BeginPaint,         (void**)&g_orig_begin_paint,      CEA_FALSE},
    {CEA_SH_WMGR,  39U, (void*)Hook_EndPaint,           (void**)&g_orig_end_paint,        CEA_FALSE},
    {CEA_SH_WMGR, 120U, (void*)Hook_SetCaretPos,        (void**)&g_orig_set_caret_pos,    CEA_FALSE}
};

extern "C" {

CEA_API DWORD CEA_Init(DWORD dwContext) {
    size_t ring_bytes = sizeof(CeaRingBufferHeader) + CEA_DEFAULT_RING_CAPACITY;
    cea::CeaWatchdogStore* store;
    cea::BootWatchdog* wd;
    bool enable_hooks = false;
    CEA_UNUSED(dwContext);

    if (!g_hdc_cs_init) {
        memset(g_hdc_table, 0, sizeof(g_hdc_table));
        InitializeCriticalSection(&g_hdc_cs);
        g_hdc_cs_init = TRUE;
    }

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
    if (g_hdc_cs_init) {
        DeleteCriticalSection(&g_hdc_cs);
        g_hdc_cs_init = FALSE;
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
