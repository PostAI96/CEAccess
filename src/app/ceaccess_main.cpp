#if defined(_WIN32_WCE)

/*
 * CEAccess interactive daemon (ceaccess.exe).
 * - Confirms BootWatchdog once shell is ready.
 * - Loads ceaccess.ini, keymap_default.ini, and userdic_en.txt.
 * - Spawns out-of-process ceaccess_tts.exe with configured backend.
 * - Connects to CEA0: + CEAccessOsmRing if installed, else Safe Mode.
 * - Runs a 40ms WM_TIMER loop draining ring events, polling touch gestures,
 *   monitoring focus changes via PollingMonitor, and executing commands.
 */

#include "cea/cea_config.h"
#include "cea/cea_input.h"
#include "cea/cea_ipc.h"
#include "cea/cea_osm.h"
#include "cea/cea_pal.h"
#include "cea/cea_speech.h"
#include "cea/cea_string.h"
#include "cea/cea_tts_proto.h"
#include "cea/cea_ui.h"
#include "cea/cea_watchdog.h"
#include "../hooks/ce_hooks.h"
#include "../pal/ce_debug_log.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <string>

static std::string JoinPath(const char* dir, const char* file) {
    if (dir == 0 || dir[0] == '\0') {
        return std::string(file ? file : "");
    }
    std::string out(dir);
    char last = out[out.size() - 1];
    if (last != '\\' && last != '/') {
        out.push_back('\\');
    }
    if (file != 0) {
        out.append(file);
    }
    return out;
}

class IpcTtsSink : public cea::CeaSpeechSink {
public:
    IpcTtsSink() : server_wnd_(0), callback_wnd_(0) {}

    void SetCallbackWindow(HWND cb) {
        callback_wnd_ = cb;
        RefreshServerWindow();
        if (server_wnd_ != 0 && callback_wnd_ != 0) {
            PostMessageW(server_wnd_, CEA_TTS_MSG_SET_CALLBACK_HWND, (WPARAM)callback_wnd_, 0);
        }
    }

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
        cea_ce_log_int("MAIN", "SendSpeak res=", (long)res);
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
    HWND callback_wnd_;
};

struct AppContext {
    HWND hwnd;
    IpcTtsSink sink;
    cea::CeaConfig cfg;
    cea::TextNormalizer norm;
    cea::SpeechQueue* speech;
    cea::InputRouter router;
    cea::HardwareKeyTracker key_tracker;
    cea::TouchZoneRecognizer touch;
    cea::OsmModel osm;
    cea::ReviewCursor* review;
    cea::WinCeWin32Probe w32_probe;
    cea::WinCeScopedGdiProbe* gdi_probe;
    cea::UiInspector* inspector;
    cea::PollingMonitor* monitor;

    HANDLE hdrv;
    HANDLE ring_map;
    void* ring_mem;
    CeaRingBuffer ring;
    HANDLE state_map;
    CeaSharedState* state;
    bool driver_mode;
    bool review_mode;

    AppContext()
        : hwnd(0),
          speech(0),
          review(0),
          gdi_probe(0),
          inspector(0),
          monitor(0),
          hdrv(INVALID_HANDLE_VALUE),
          ring_map(0),
          ring_mem(0),
          state_map(0),
          state(0),
          driver_mode(false),
          review_mode(false) {
        memset(&ring, 0, sizeof(ring));
    }
};

static AppContext* g_app = 0;

static void LoadAllConfigs(AppContext* app) {
    char cfg_dir[MAX_PATH];
    app->cfg.ResetDefaults();
    app->router.LoadDefaults();
    app->norm.UserDict().Clear();

    if (cea_pal_get_config_dir(cfg_dir, sizeof(cfg_dir))) {
        std::string ini_path = JoinPath(cfg_dir, "ceaccess.ini");
        app->cfg.LoadFromIniFile(ini_path.c_str());

        std::string key_path = JoinPath(cfg_dir, "keymap_default.ini");
        app->router.LoadKeymapIniFile(key_path.c_str());

        std::string dict_path = JoinPath(cfg_dir, "userdic_en.txt");
        app->norm.UserDict().LoadFromFile(dict_path.c_str());
    }

    app->norm.SetPunctuationLevel(app->cfg.punctuation_level);
    app->key_tracker.SetLongPressMs(app->cfg.long_press_ms);
    app->touch.SetZoneMarginPercent(app->cfg.zone_margin_pct);
    app->touch.SetScreenSize(GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    app->speech->SetRate(app->cfg.tts_rate);
    app->speech->SetVolume(app->cfg.tts_volume);
    app->speech->SetPitch(app->cfg.tts_pitch);
}

static void LaunchTtsServer(const std::string& backend) {
    char exe_dir[MAX_PATH];
    if (!cea_pal_get_exe_dir(exe_dir, sizeof(exe_dir))) {
        return;
    }
    std::string tts_path = JoinPath(exe_dir, "ceaccess_tts.exe");
    wchar_t wpath[MAX_PATH];
    cea_utf8_to_wch(wpath, MAX_PATH, tts_path.c_str());

    std::string args = "--backend=";
    args.append(backend);
    wchar_t wargs[128];
    cea_utf8_to_wch(wargs, 128, args.c_str());

    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof(pi));
    cea_ce_log_wstr("MAIN", "Launching TTS: ", wpath);
    cea_ce_log_wstr("MAIN", "TTS args: ", wargs);
    if (CreateProcessW(wpath, wargs, 0, 0, FALSE, 0, 0, 0, 0, &pi)) {
        cea_ce_log("MAIN", "LaunchTtsServer CreateProcessW OK");
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        cea_ce_log_int("MAIN", "LaunchTtsServer CreateProcessW FAILED err=", (long)GetLastError());
    }
}

static void SpeakTime(cea::SpeechQueue* speech) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t buf[64];
    GetTimeFormatW(LOCALE_USER_DEFAULT, TIME_NOSECONDS, &st, 0, buf, 64);
    speech->Speak(cea::WString(buf));
}

static void SpeakBatteryStatus(cea::SpeechQueue* speech) {
    SYSTEM_POWER_STATUS_EX pwr;
    memset(&pwr, 0, sizeof(pwr));
    if (GetSystemPowerStatusEx(&pwr, TRUE)) {
        cea::WString msg = cea::wfrom_ascii("Battery ");
        if (pwr.BatteryLifePercent <= 100) {
            msg.append(cea::wi32((cea_i32)pwr.BatteryLifePercent));
            msg.append(cea::wfrom_ascii(" percent"));
        } else {
            msg.append(cea::wfrom_ascii("unknown"));
        }
        if (pwr.ACLineStatus == 1) {
            msg.append(cea::wfrom_ascii(", charging"));
        }
        speech->Speak(msg);
    } else {
        speech->Speak(cea::wfrom_ascii("Status unavailable"));
    }
}

static void ExecuteCommand(AppContext* app, cea::CeaCommandId cmd) {
    if (app == 0 || cmd == cea::CEA_CMD_NONE) {
        return;
    }

    switch (cmd) {
        case cea::CEA_CMD_READ_FOCUS: {
            HWND focus = GetFocus();
            if (focus == 0) focus = GetForegroundWindow();
            cea::CeaControlInfo info;
            if (focus != 0 && app->inspector->InspectControl((cea_u32)(size_t)focus, &info)) {
                app->speech->Speak(app->inspector->FormatAnnouncement(info));
            }
            break;
        }
        case cea::CEA_CMD_READ_TITLE: {
            HWND fg = GetForegroundWindow();
            cea::WString title;
            if (fg != 0 && app->w32_probe.QueryWindowTitle((cea_u32)(size_t)fg, &title)) {
                app->speech->Speak(title);
            }
            break;
        }
        case cea::CEA_CMD_READ_SCREEN: {
            CeaRect all = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
            cea::WString txt = app->osm.GetTextInRect(all, 0);
            if (!txt.empty()) {
                app->speech->Speak(txt);
            } else {
                HWND fg = GetForegroundWindow();
                cea::WString title;
                if (fg != 0 && app->w32_probe.QueryWindowTitle((cea_u32)(size_t)fg, &title)) {
                    app->speech->Speak(title);
                } else {
                    app->speech->Speak(cea::wfrom_ascii("No screen text captured"));
                }
            }
            break;
        }
        case cea::CEA_CMD_READ_TIME:
            SpeakTime(app->speech);
            break;
        case cea::CEA_CMD_READ_STATUS:
            SpeakBatteryStatus(app->speech);
            break;
        case cea::CEA_CMD_STOP_SPEECH:
            app->speech->Stop();
            break;
        case cea::CEA_CMD_TOGGLE_MUTE:
            app->speech->SetMute(!app->speech->IsMuted());
            if (!app->speech->IsMuted()) {
                app->speech->Speak(cea::wfrom_ascii("Speech on"));
            }
            break;
        case cea::CEA_CMD_RATE_UP:
            app->speech->AdjustRate(10);
            app->speech->Speak(cea::wfrom_ascii("Rate ") + cea::wi32(app->speech->GetRate()));
            break;
        case cea::CEA_CMD_RATE_DOWN:
            app->speech->AdjustRate(-10);
            app->speech->Speak(cea::wfrom_ascii("Rate ") + cea::wi32(app->speech->GetRate()));
            break;
        case cea::CEA_CMD_VOLUME_UP:
            app->speech->AdjustVolume(10);
            app->speech->Speak(cea::wfrom_ascii("Volume ") + cea::wi32(app->speech->GetVolume()));
            break;
        case cea::CEA_CMD_VOLUME_DOWN:
            app->speech->AdjustVolume(-10);
            app->speech->Speak(cea::wfrom_ascii("Volume ") + cea::wi32(app->speech->GetVolume()));
            break;
        case cea::CEA_CMD_PITCH_UP:
            app->speech->AdjustPitch(10);
            app->speech->Speak(cea::wfrom_ascii("Pitch ") + cea::wi32(app->speech->GetPitch()));
            break;
        case cea::CEA_CMD_PITCH_DOWN:
            app->speech->AdjustPitch(-10);
            app->speech->Speak(cea::wfrom_ascii("Pitch ") + cea::wi32(app->speech->GetPitch()));
            break;
        case cea::CEA_CMD_REPEAT_LAST:
            app->speech->RepeatLast();
            break;
        case cea::CEA_CMD_SPELL_LAST:
            app->speech->SpellLast();
            break;
        case cea::CEA_CMD_SPELL_PHONETIC:
            app->speech->SpellLastPhonetic();
            break;
        case cea::CEA_CMD_REVIEW_TOGGLE: {
            app->review_mode = !app->review_mode;
            if (app->review_mode) {
                CeaRect all = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
                app->review->Refresh(all, 0);
                if (app->review->HasContent()) {
                    app->speech->Speak(cea::wfrom_ascii("Review on. ") + app->review->GetCurrentLine());
                } else {
                    app->speech->Speak(cea::wfrom_ascii("Review on, empty"));
                }
            } else {
                app->speech->Speak(cea::wfrom_ascii("Review off"));
            }
            break;
        }
        case cea::CEA_CMD_REVIEW_UP:
            if (app->review->MoveLineUp()) app->speech->Speak(app->review->GetCurrentLine());
            break;
        case cea::CEA_CMD_REVIEW_DOWN:
            if (app->review->MoveLineDown()) app->speech->Speak(app->review->GetCurrentLine());
            break;
        case cea::CEA_CMD_REVIEW_PREV_WORD:
            if (app->review->MovePrevWord()) app->speech->Speak(app->review->GetCurrentWord());
            break;
        case cea::CEA_CMD_REVIEW_NEXT_WORD:
            if (app->review->MoveNextWord()) app->speech->Speak(app->review->GetCurrentWord());
            break;
        case cea::CEA_CMD_REVIEW_CURRENT_LINE:
            app->speech->Speak(app->review->GetCurrentLine());
            break;
        case cea::CEA_CMD_REVIEW_CURRENT_WORD:
            app->speech->Speak(app->review->GetCurrentWord());
            break;
        case cea::CEA_CMD_REVIEW_CURRENT_CHAR:
            app->speech->Speak(app->review->GetCurrentChar());
            break;
        case cea::CEA_CMD_REVIEW_TOP:
            if (app->review->MoveToTop()) app->speech->Speak(app->review->GetCurrentLine());
            break;
        case cea::CEA_CMD_REVIEW_BOTTOM:
            if (app->review->MoveToBottom()) app->speech->Speak(app->review->GetCurrentLine());
            break;
        case cea::CEA_CMD_REVIEW_ACTIVATE: {
            if (app->review->HasContent()) {
                CeaPoint pt = app->review->GetCurrentPoint();
                DWORD mx = (DWORD)((pt.x * 65535) / (GetSystemMetrics(SM_CXSCREEN) > 0 ? GetSystemMetrics(SM_CXSCREEN) : 1));
                DWORD my = (DWORD)((pt.y * 65535) / (GetSystemMetrics(SM_CYSCREEN) > 0 ? GetSystemMetrics(SM_CYSCREEN) : 1));
                mouse_event(MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE | MOUSEEVENTF_LEFTDOWN, mx, my, 0, 0);
                mouse_event(MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE | MOUSEEVENTF_LEFTUP, mx, my, 0, 0);
            }
            break;
        }
        case cea::CEA_CMD_TOGGLE_STYLUS_MODE:
            if (app->driver_mode && app->state != 0) {
                cea_u32 next_mode = (app->state->stylus_mode == CEA_STYLUS_MODE_EXPLORE)
                                        ? CEA_STYLUS_MODE_PASSTHROUGH
                                        : CEA_STYLUS_MODE_EXPLORE;
                DWORD dummy = 0;
                DeviceIoControl(app->hdrv, CEA_IOCTL_SET_STYLUS_MODE,
                                &next_mode, sizeof(next_mode), 0, 0, &dummy, 0);
                app->speech->Speak(cea::wfrom_ascii(
                    next_mode == CEA_STYLUS_MODE_EXPLORE ? "Explore mode" : "Stylus pass through"));
            }
            break;
        case cea::CEA_CMD_TOGGLE_PUNCTUATION: {
            int next_p = ((int)app->norm.GetPunctuationLevel() + 1) % 4;
            app->norm.SetPunctuationLevel((cea::CeaPunctuationLevel)next_p);
            const char* names[4] = {"Punctuation none", "Punctuation some", "Punctuation most", "Punctuation all"};
            app->speech->Speak(cea::wfrom_ascii(names[next_p]));
            break;
        }
        case cea::CEA_CMD_TOGGLE_KEY_ECHO: {
            int next_e = ((int)app->cfg.key_echo + 1) % 4;
            app->cfg.key_echo = (cea::CeaKeyEchoMode)next_e;
            const char* names[4] = {"Key echo off", "Key echo characters", "Key echo words", "Key echo both"};
            app->speech->Speak(cea::wfrom_ascii(names[next_e]));
            break;
        }
        case cea::CEA_CMD_RELOAD_CONFIG:
            LoadAllConfigs(app);
            app->speech->Speak(cea::wfrom_ascii("Configuration reloaded"));
            break;
        case cea::CEA_CMD_QUIT:
            app->speech->Speak(cea::wfrom_ascii("CEAccess exiting"));
            DestroyWindow(app->hwnd);
            break;
        default:
            break;
    }
}

static void DrainDriverRing(AppContext* app) {
    if (!app->driver_mode || app->ring.hdr == 0) {
        return;
    }
    CeaOsmEventHeader hdr;
    cea_u8 payload[CEA_MAX_OSM_RECORD_PAYLOAD];
    size_t pbytes = 0;

    for (int i = 0; i < 64; ++i) {
        if (!cea_ring_read(&app->ring, &hdr, payload, sizeof(payload), &pbytes)) {
            break;
        }
        switch (hdr.type) {
            case CEA_OSM_EVT_TEXT_OUT:
            case CEA_OSM_EVT_CLEAR_RECT:
            case CEA_OSM_EVT_BLIT_TRANSFER:
            case CEA_OSM_EVT_DC_CREATE:
            case CEA_OSM_EVT_DC_DELETE:
                app->osm.ApplyEvent(hdr, payload);
                break;

            case CEA_OSM_EVT_TOUCH_EVENT: {
                bool is_up = (hdr.fg_color & 0x80U) != 0; /* TOUCH_EVENT_UP heuristic */
                if (is_up) {
                    cea::CeaTouchGesture g = app->touch.OnTouchUp(hdr.aux_pt.x, hdr.aux_pt.y, hdr.tick_ms);
                    ExecuteCommand(app, app->router.ResolveGesture(g, hdr.tick_ms));
                } else {
                    app->touch.OnTouchDown(hdr.aux_pt.x, hdr.aux_pt.y, hdr.tick_ms);
                }
                break;
            }

            case CEA_OSM_EVT_KEY_EVENT: {
                cea_u32 vk = hdr.fg_color;
                bool is_up = (hdr.bg_color & 0x8000U) != 0; /* KeyStateDownFlag clear */
                if (is_up) {
                    app->key_tracker.OnKeyUp(vk, hdr.tick_ms);
                } else {
                    app->key_tracker.OnKeyDown(vk, hdr.tick_ms);
                }
                break;
            }

            default:
                break;
        }
    }
}

static void AttachDriverIpc(AppContext* app) {
    if (app->cfg.safe_mode_only) {
        return;
    }
    app->hdrv = CreateFileW(L"CEA0:", GENERIC_READ | GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE,
                            0, OPEN_EXISTING, 0, 0);
    if (app->hdrv == INVALID_HANDLE_VALUE || app->hdrv == 0) {
        app->hdrv = INVALID_HANDLE_VALUE;
        return;
    }

    size_t ring_bytes = sizeof(CeaRingBufferHeader) + CEA_DEFAULT_RING_CAPACITY;
    app->ring_map = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE,
                                       0, (DWORD)ring_bytes, L"CEAccessOsmRing");
    if (app->ring_map != 0) {
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            app->ring_mem = MapViewOfFile(app->ring_map, FILE_MAP_ALL_ACCESS, 0, 0, ring_bytes);
            if (app->ring_mem != 0) {
                cea_ring_attach(&app->ring, app->ring_mem, ring_bytes);
            }
        } else {
            CloseHandle(app->ring_map);
            app->ring_map = 0;
        }
    }

    app->state_map = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE,
                                        0, sizeof(CeaSharedState), L"CEAccessSharedState");
    if (app->state_map != 0) {
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            app->state = (CeaSharedState*)MapViewOfFile(app->state_map, FILE_MAP_ALL_ACCESS,
                                                        0, 0, sizeof(CeaSharedState));
        } else {
            CloseHandle(app->state_map);
            app->state_map = 0;
        }
    }

    app->driver_mode = (app->ring.hdr != 0);
}

static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_app == 0) {
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    switch (msg) {
        case CEA_TTS_EVT_INDEX_MARK:
            g_app->speech->OnUtteranceFinished((cea_u32)wp);
            return 0;

        case WM_HOTKEY: {
            switch (wp) {
                case 1: ExecuteCommand(g_app, cea::CEA_CMD_READ_FOCUS); break;
                case 2: ExecuteCommand(g_app, cea::CEA_CMD_READ_TITLE); break;
                case 3: ExecuteCommand(g_app, cea::CEA_CMD_READ_SCREEN); break;
                case 4: ExecuteCommand(g_app, cea::CEA_CMD_STOP_SPEECH); break;
                case 5: ExecuteCommand(g_app, cea::CEA_CMD_READ_TIME); break;
                case 6: ExecuteCommand(g_app, cea::CEA_CMD_READ_STATUS); break;
                case 7: ExecuteCommand(g_app, cea::CEA_CMD_REPEAT_LAST); break;
                case 8: ExecuteCommand(g_app, cea::CEA_CMD_REVIEW_TOGGLE); break;
                default: break;
            }
            return 0;
        }

        case WM_TIMER: {
            DrainDriverRing(g_app);
            cea::CeaTouchGesture g = g_app->touch.PollPendingTap(GetTickCount());
            if (g != cea::CEA_GESTURE_NONE) {
                ExecuteCommand(g_app, g_app->router.ResolveGesture(g, GetTickCount()));
            }
            cea::WString announcement;
            bool fg_changed = false;
            if (g_app->monitor->PollOnce(&announcement, &fg_changed)) {
                g_app->speech->Speak(announcement, fg_changed);
            }
            return 0;
        }

        case WM_DESTROY:
            KillTimer(hwnd, 1);
            g_app->monitor->UnregisterGlobalHotkeys(hwnd);
            PostQuitMessage(0);
            return 0;

        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nShow) {
    CEA_UNUSED(hPrev);
    CEA_UNUSED(lpCmdLine);
    CEA_UNUSED(nShow);

    cea_ce_log("MAIN", "ceaccess.exe started");

    /* Confirm shell boot to watchdog */
    cea::CeaWatchdogStore* store = cea::cea_pal_create_watchdog_store();
    if (store != 0) {
        cea::BootWatchdog wd(store);
        wd.OnShellBootConfirmed();
        cea::cea_pal_destroy_watchdog_store(store);
    }

    AppContext app;
    g_app = &app;
    app.speech = new cea::SpeechQueue(&app.sink, &app.norm);
    app.review = new cea::ReviewCursor(&app.osm);

    LoadAllConfigs(&app);
    LaunchTtsServer(app.cfg.tts_backend);

    bool tts_ready = false;
    DWORD wait_ms = 0;
    for (int i = 0; i < 150; ++i) {
        if (FindWindowW(L"CEAccessTtsServerWnd", 0) != 0) {
            tts_ready = true;
            break;
        }
        Sleep(100);
        wait_ms += 100;
    }
    cea_ce_log_int("MAIN", tts_ready ? "TTS window ready after ms=" : "TTS window WAIT TIMEOUT ms=",
                   (long)wait_ms);

    AttachDriverIpc(&app);
    app.gdi_probe = new cea::WinCeScopedGdiProbe(app.hdrv, &app.osm);
    app.inspector = new cea::UiInspector(&app.w32_probe, &app.osm, app.gdi_probe);
    app.monitor = new cea::PollingMonitor(app.inspector);

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"CEAccessMainWnd";
    RegisterClassW(&wc);

    app.hwnd = CreateWindowW(L"CEAccessMainWnd", L"CEAccess",
                             0, 0, 0, 0, 0, 0, 0, hInst, 0);
    if (app.hwnd != 0) {
        app.sink.SetCallbackWindow(app.hwnd);
        app.sink.SendSetRate(app.cfg.tts_rate);
        app.sink.SendSetVolume(app.cfg.tts_volume);
        app.sink.SendSetPitch(app.cfg.tts_pitch);
        app.monitor->RegisterGlobalHotkeys(app.hwnd);
        SetTimer(app.hwnd, 1, 40, 0);
    }

    cea_ce_log_int("MAIN", "driver_mode=", app.driver_mode ? 1L : 0L);
    if (app.driver_mode) {
        cea_ce_log("MAIN", "Speaking: CEAccess ready");
        app.speech->Speak(cea::wfrom_ascii("CEAccess ready"));
    } else {
        cea_ce_log("MAIN", "Speaking: CEAccess safe mode ready");
        app.speech->Speak(cea::wfrom_ascii("CEAccess safe mode ready"));
    }

    MSG msg;
    while (GetMessageW(&msg, 0, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    delete app.monitor;
    delete app.inspector;
    delete app.gdi_probe;
    delete app.review;
    delete app.speech;
    g_app = 0;

    if (app.state != 0) UnmapViewOfFile(app.state);
    if (app.state_map != 0) CloseHandle(app.state_map);
    if (app.ring_mem != 0) UnmapViewOfFile(app.ring_mem);
    if (app.ring_map != 0) CloseHandle(app.ring_map);
    if (app.hdrv != INVALID_HANDLE_VALUE && app.hdrv != 0) CloseHandle(app.hdrv);
    return 0;
}

#endif /* _WIN32_WCE */
