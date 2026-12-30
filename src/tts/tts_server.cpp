#if defined(_WIN32_WCE)

/*
 * Standalone out-of-process TTS server (ceaccess_tts.exe).
 * Supports command-line flags:
 *   --backend=espeak|sapi|mock
 *   --data-path=<path-to-espeak-ng-data>
 */

#include "cea/cea_tts_proto.h"
#include "cea/cea_string.h"
#include "../pal/ce_debug_log.h"
#include <windows.h>
#include <string>

static cea::CeaTtsBackend* g_backend = 0;
static HWND g_callback_hwnd = 0;

class Win32TtsCallback : public cea::CeaTtsCallback {
public:
    virtual void OnIndexMark(cea_u32 mark_id, bool finished) {
        if (g_callback_hwnd != 0 && IsWindow(g_callback_hwnd)) {
            PostMessageW(g_callback_hwnd,
                         CEA_TTS_EVT_INDEX_MARK,
                         (WPARAM)mark_id,
                         (LPARAM)(finished ? 0 : 1));
        }
    }
};

static Win32TtsCallback g_cb;

static LRESULT CALLBACK TtsWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COPYDATA) {
        const COPYDATASTRUCT* cds = (const COPYDATASTRUCT*)lp;
        if (cds != 0 && cds->dwData == CEA_TTS_COPYDATA_SPEAK &&
            cds->lpData != 0 && cds->cbData >= sizeof(CeaTtsSpeakPacket)) {
            const CeaTtsSpeakPacket* pkt = (const CeaTtsSpeakPacket*)cds->lpData;
            if (pkt->version == CEA_PROTOCOL_VERSION && g_backend != 0) {
                cea_ce_log_int("TTS", "WM_COPYDATA speak len=", (long)pkt->text_len);
                cea_ce_log_wstr("TTS", "Speak text: ", (const wchar_t*)pkt->text);
                if ((pkt->flags & CEA_TTS_FLAG_INTERRUPT) != 0) {
                    g_backend->Stop();
                }
                g_backend->SpeakAsync(pkt->text, pkt->flags, pkt->index_mark_id);
                return 1;
            }
        }
        return 0;
    }

    switch (msg) {
        case CEA_TTS_MSG_STOP:
            if (g_backend != 0) g_backend->Stop();
            return 1;
        case CEA_TTS_MSG_PAUSE:
            if (g_backend != 0) g_backend->Pause();
            return 1;
        case CEA_TTS_MSG_RESUME:
            if (g_backend != 0) g_backend->Resume();
            return 1;
        case CEA_TTS_MSG_SET_RATE:
            return (g_backend != 0 && g_backend->SetRate((cea_i32)wp)) ? 1 : 0;
        case CEA_TTS_MSG_SET_VOLUME:
            return (g_backend != 0 && g_backend->SetVolume((cea_i32)wp)) ? 1 : 0;
        case CEA_TTS_MSG_SET_PITCH:
            return (g_backend != 0 && g_backend->SetPitch((cea_i32)wp)) ? 1 : 0;
        case CEA_TTS_MSG_SET_VOICE:
            return (g_backend != 0 && g_backend->SetVoice((cea_i32)wp)) ? 1 : 0;
        case CEA_TTS_MSG_SET_CALLBACK_HWND:
            g_callback_hwnd = (HWND)wp;
            return 1;
        case CEA_TTS_MSG_GET_STATUS: {
            DWORD st = 0;
            if (g_backend != 0) {
                st |= CEA_TTS_STATUS_READY;
                if (g_backend->IsSpeaking()) st |= CEA_TTS_STATUS_SPEAKING;
            }
            return (LRESULT)st;
        }
        case CEA_TTS_MSG_SHUTDOWN:
            DestroyWindow(hwnd);
            return 1;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

static std::string ParseArgValue(const wchar_t* cmdline, const wchar_t* key) {
    const wchar_t* p = cea_wstr(cmdline, key);
    if (p == 0) {
        return std::string();
    }
    p += cea_wlen(key);
    wchar_t stop = L' ';
    if (*p == L'"') {
        stop = L'"';
        ++p;
    }
    wchar_t buf[MAX_PATH];
    size_t i = 0;
    while (p[i] != 0 && p[i] != stop && i + 1 < MAX_PATH) {
        buf[i] = p[i];
        ++i;
    }
    buf[i] = 0;
    return cea::wto_utf8(buf);
}

static cea::CeaTtsBackend* SelectBackend(const wchar_t* cmdline) {
    if (cmdline != 0) {
        if (cea_wstr(cmdline, L"mock") != 0) {
            return cea::CreateMockTtsBackend();
        }
        if (cea_wstr(cmdline, L"sapi") != 0) {
            return cea::CreateSapiTtsBackend();
        }
    }
    return cea::CreateEspeakTtsBackend();
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nShow) {
    CEA_UNUSED(hPrev);
    CEA_UNUSED(nShow);

    cea_ce_log_wstr("TTS", "ceaccess_tts.exe started cmd=", lpCmdLine ? lpCmdLine : L"");

    HANDLE hmutex = CreateMutexW(0, TRUE, L"CEAccessTtsServerMutex");
    if (hmutex == 0) {
        cea_ce_log_int("TTS", "CreateMutexW FAILED err=", (long)GetLastError());
        return 1;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        cea_ce_log("TTS", "Mutex already exists; exiting");
        CloseHandle(hmutex);
        return 0;
    }

    std::string data_path = ParseArgValue(lpCmdLine, L"--data-path=");
    const char* dp = data_path.empty() ? 0 : data_path.c_str();

    g_backend = SelectBackend(lpCmdLine);
    cea_ce_log("TTS", (std::string("Selected backend: ") +
                       (g_backend != 0 ? g_backend->GetBackendName() : "<null>")).c_str());
    if (g_backend == 0 || !g_backend->Initialize(dp)) {
        cea_ce_log("TTS", "Primary backend init failed; trying SAPI");
        /* Fallback to SAPI, then Mock so server stays reachable */
        delete g_backend;
        g_backend = cea::CreateSapiTtsBackend();
        if (g_backend == 0 || !g_backend->Initialize(dp)) {
            cea_ce_log("TTS", "SAPI init failed; falling back to Mock");
            delete g_backend;
            g_backend = cea::CreateMockTtsBackend();
            if (g_backend == 0 || !g_backend->Initialize(0)) {
                cea_ce_log("TTS", "Mock init failed; exiting");
                delete g_backend;
                g_backend = 0;
                CloseHandle(hmutex);
                return 2;
            }
        }
    }
    cea_ce_log("TTS", (std::string("Active backend ready: ") + g_backend->GetBackendName()).c_str());
    g_backend->SetCallback(&g_cb);

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = TtsWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"CEAccessTtsServerWnd";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowW(L"CEAccessTtsServerWnd",
                              L"CEAccess TTS Server",
                              0, 0, 0, 0, 0,
                              0, 0, hInst, 0);
    if (hwnd == 0) {
        cea_ce_log_int("TTS", "CreateWindowW FAILED err=", (long)GetLastError());
        g_backend->Shutdown();
        delete g_backend;
        g_backend = 0;
        CloseHandle(hmutex);
        return 3;
    }
    cea_ce_log("TTS", "CEAccessTtsServerWnd created");

    MSG msg;
    while (GetMessageW(&msg, 0, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    g_backend->Shutdown();
    delete g_backend;
    g_backend = 0;
    CloseHandle(hmutex);
    return 0;
}

#endif /* _WIN32_WCE */
