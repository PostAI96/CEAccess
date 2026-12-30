#if defined(_WIN32_WCE)

/*
 * CEAccess main daemon (ceaccess.exe).
 * - Confirms BootWatchdog once shell is ready.
 * - Spawns out-of-process ceaccess_tts.exe.
 * - Connects to CEA0: stream driver if installed; otherwise operates in
 *   zero-hook safe PollingMonitor mode.
 * - Loads config/keymap_default.ini and userdic_en.txt from config dir.
 */

#include "cea/cea_ipc.h"
#include "cea/cea_input.h"
#include "cea/cea_osm.h"
#include "cea/cea_pal.h"
#include "cea/cea_speech.h"
#include "cea/cea_tts_proto.h"
#include "cea/cea_ui.h"
#include "cea/cea_watchdog.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>

class IpcTtsSink : public cea::CeaSpeechSink {
public:
    IpcTtsSink() : server_wnd_(0) {}

    void RefreshServerWindow() {
        server_wnd_ = FindWindowW(L"CEAccessTtsServerWnd", 0);
    }

    virtual bool SendSpeak(const cea::WString& text, cea_u32 flags, cea_u32 mark_id) {
        if (server_wnd_ == 0 || !IsWindow(server_wnd_)) {
            RefreshServerWindow();
        }
        if (server_wnd_ == 0) {
            return false;
        }
        cea_u32 len = (cea_u32)text.size();
        if (len > CEA_TTS_MAX_PACKET_CHARS) {
            len = CEA_TTS_MAX_PACKET_CHARS;
        }
        size_t sz = cea_tts_packet_size(len);
        cea_u8* raw = new cea_u8[sz];
        CeaTtsSpeakPacket* pkt = (CeaTtsSpeakPacket*)raw;
        pkt->version = CEA_PROTOCOL_VERSION;
        pkt->flags = flags;
        pkt->index_mark_id = mark_id;
        pkt->text_len = len;
        memcpy(pkt->text, text.c_str(), len * sizeof(cea_wch));
        pkt->text[len] = 0;

        COPYDATASTRUCT cds;
        cds.dwData = CEA_TTS_COPYDATA_SPEAK;
        cds.cbData = (DWORD)sz;
        cds.lpData = pkt;

        LRESULT res = SendMessageW(server_wnd_, WM_COPYDATA, 0, (LPARAM)&cds);
        delete[] raw;
        return res != 0;
    }

    virtual void SendStop() {
        if (server_wnd_ != 0 && IsWindow(server_wnd_)) {
            PostMessageW(server_wnd_, CEA_TTS_MSG_STOP, 0, 0);
        }
    }

    virtual void SendSetRate(cea_i32 rate) {
        if (server_wnd_ != 0 && IsWindow(server_wnd_)) {
            PostMessageW(server_wnd_, CEA_TTS_MSG_SET_RATE, (WPARAM)rate, 0);
        }
    }

    virtual void SendSetVolume(cea_i32 volume) {
        if (server_wnd_ != 0 && IsWindow(server_wnd_)) {
            PostMessageW(server_wnd_, CEA_TTS_MSG_SET_VOLUME, (WPARAM)volume, 0);
        }
    }

    virtual void SendSetPitch(cea_i32 pitch) {
        if (server_wnd_ != 0 && IsWindow(server_wnd_)) {
            PostMessageW(server_wnd_, CEA_TTS_MSG_SET_PITCH, (WPARAM)pitch, 0);
        }
    }

private:
    HWND server_wnd_;
};

static void LaunchTtsServer(void) {
    char exe_dir[MAX_PATH];
    if (!cea_pal_get_exe_dir(exe_dir, sizeof(exe_dir))) {
        return;
    }
    char tts_path[MAX_PATH];
    sprintf(tts_path, "%s\\ceaccess_tts.exe", exe_dir);
    wchar_t wpath[MAX_PATH];
    cea_utf8_to_wch(wpath, MAX_PATH, tts_path);

    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof(pi));
    if (CreateProcessW(wpath, 0, 0, 0, FALSE, 0, 0, 0, 0, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nShow) {
    CEA_UNUSED(hInst);
    CEA_UNUSED(hPrev);
    CEA_UNUSED(lpCmdLine);
    CEA_UNUSED(nShow);

    /* Confirm shell boot to watchdog */
    cea::CeaWatchdogStore* store = cea::cea_pal_create_watchdog_store();
    if (store != 0) {
        cea::BootWatchdog wd(store);
        wd.OnShellBootConfirmed();
        cea::cea_pal_destroy_watchdog_store(store);
    }

    LaunchTtsServer();
    Sleep(250);

    IpcTtsSink sink;
    cea::TextNormalizer norm;
    cea::SpeechQueue speech(&sink, &norm);
    cea::InputRouter router;
    router.LoadDefaults();

    char cfg_dir[MAX_PATH];
    if (cea_pal_get_config_dir(cfg_dir, sizeof(cfg_dir))) {
        char path[MAX_PATH];
        sprintf(path, "%s\\keymap_default.ini", cfg_dir);
        router.LoadKeymapIniFile(path);
        sprintf(path, "%s\\userdic_en.txt", cfg_dir);
        norm.UserDict().LoadFromFile(path);
    }

    HANDLE hdrv = CreateFileW(L"CEA0:", GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE,
                              0, OPEN_EXISTING, 0, 0);
    bool driver_mode = (hdrv != INVALID_HANDLE_VALUE && hdrv != 0);

    if (driver_mode) {
        speech.Speak(cea::wfrom_ascii("CEAccess ready"));
    } else {
        speech.Speak(cea::wfrom_ascii("CEAccess safe mode ready"));
    }

    MSG msg;
    while (GetMessageW(&msg, 0, 0, 0) > 0) {
        if (msg.message == CEA_TTS_EVT_INDEX_MARK) {
            speech.OnUtteranceFinished((cea_u32)msg.wParam);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (driver_mode) {
        CloseHandle(hdrv);
    }
    return 0;
}

#endif /* _WIN32_WCE */
