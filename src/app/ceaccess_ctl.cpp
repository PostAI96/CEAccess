#if defined(_WIN32_WCE)

/*
 * CEAccess CLI control & diagnostics utility (ceaccess_ctl.exe).
 * Supported arguments:
 *   --speak <text>    Send utterance to running TTS server
 *   --stop            Stop active speech
 *   --status          Query TTS server and watchdog status
 *   --watchdog-reset  Clear SafeLock and reset FailedBoots counter
 *   --safe-mode       Disable CEA0: hooks if driver is loaded
 */

#include "cea/cea_ipc.h"
#include "cea/cea_pal.h"
#include "cea/cea_string.h"
#include "cea/cea_tts_proto.h"
#include "cea/cea_watchdog.h"
#include <windows.h>
#include <string.h>

static void SpeakText(const wchar_t* text) {
    HWND wnd = FindWindowW(L"CEAccessTtsServerWnd", 0);
    if (wnd == 0 || text == 0) {
        return;
    }
    cea_u32 len = (cea_u32)cea_wlen(text);
    if (len > CEA_TTS_MAX_PACKET_CHARS) {
        len = CEA_TTS_MAX_PACKET_CHARS;
    }
    size_t sz = cea_tts_packet_size(len);
    cea_u8* raw = new cea_u8[sz];
    CeaTtsSpeakPacket* pkt = (CeaTtsSpeakPacket*)raw;
    pkt->version = CEA_PROTOCOL_VERSION;
    pkt->flags = CEA_TTS_FLAG_INTERRUPT;
    pkt->index_mark_id = 0;
    pkt->text_len = len;
    memcpy(pkt->text, text, len * sizeof(cea_wch));
    pkt->text[len] = 0;

    COPYDATASTRUCT cds;
    cds.dwData = CEA_TTS_COPYDATA_SPEAK;
    cds.cbData = (DWORD)sz;
    cds.lpData = pkt;
    SendMessageW(wnd, WM_COPYDATA, 0, (LPARAM)&cds);
    delete[] raw;
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nShow) {
    CEA_UNUSED(hInst);
    CEA_UNUSED(hPrev);
    CEA_UNUSED(nShow);

    if (lpCmdLine == 0 || lpCmdLine[0] == 0) {
        return 1;
    }

    if (cea_wstr(lpCmdLine, L"--stop") != 0) {
        HWND wnd = FindWindowW(L"CEAccessTtsServerWnd", 0);
        if (wnd != 0) {
            PostMessageW(wnd, CEA_TTS_MSG_STOP, 0, 0);
            return 0;
        }
        return 2;
    }

    if (cea_wstr(lpCmdLine, L"--watchdog-reset") != 0) {
        cea::CeaWatchdogStore* store = cea::cea_pal_create_watchdog_store();
        if (store != 0) {
            cea::BootWatchdog wd(store);
            wd.ResetSafeLock();
            cea::cea_pal_destroy_watchdog_store(store);
            return 0;
        }
        return 3;
    }

    if (cea_wstr(lpCmdLine, L"--safe-mode") != 0) {
        HANDLE hdrv = CreateFileW(L"CEA0:", GENERIC_READ | GENERIC_WRITE,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  0, OPEN_EXISTING, 0, 0);
        if (hdrv != INVALID_HANDLE_VALUE && hdrv != 0) {
            cea_u32 enabled = 0;
            DWORD dummy = 0;
            DeviceIoControl(hdrv, CEA_IOCTL_SET_ENABLED,
                            &enabled, sizeof(enabled), 0, 0, &dummy, 0);
            CloseHandle(hdrv);
            return 0;
        }
        return 4;
    }

    const wchar_t* speak_arg = cea_wstr(lpCmdLine, L"--speak ");
    if (speak_arg != 0) {
        SpeakText(speak_arg + 8);
        return 0;
    }

    if (cea_wstr(lpCmdLine, L"--status") != 0) {
        HWND wnd = FindWindowW(L"CEAccessTtsServerWnd", 0);
        if (wnd != 0) {
            LRESULT st = SendMessageW(wnd, CEA_TTS_MSG_GET_STATUS, 0, 0);
            return ((st & CEA_TTS_STATUS_READY) != 0) ? 0 : 5;
        }
        return 5;
    }

    return 1;
}

#endif /* _WIN32_WCE */
