#include "cea/cea_tts_proto.h"
#include "cea/cea_string.h"
#include <string.h>
#include <vector>
#include <string>

#if defined(_WIN32_WCE)
#include "wave_player.h"
#include "../pal/ce_debug_log.h"
#include <windows.h>
#elif defined(CEA_HOST_DLOPEN_ESPEAK)
#include <dlfcn.h>
#endif

/*
 * Pluggable eSpeak NG TTS backend adapter (C ABI loaded dynamically).
 * - On Windows CE: loads espeak-ng.dll (built via scripts/build_espeak_wince.sh)
 *   and streams 22050 Hz 16-bit mono PCM chunks into WavePlayer on a worker thread.
 * - On macOS/Linux host (when compiled with -DCEA_HOST_DLOPEN_ESPEAK): dynamically
 *   loads libespeak-ng via dlopen() for real PCM synthesis verification tests.
 */

namespace cea {

/* Subset of espeak-ng speak_lib.h constants & C ABI */
enum {
    CEA_ESPEAK_OUTPUT_RETRIEVAL = 2,
    CEA_ESPEAK_CHARS_UTF8       = 1,
    CEA_ESPEAK_ENDPAUSE         = 0x1000,
    CEA_ESPEAK_PARAM_RATE       = 1,
    CEA_ESPEAK_PARAM_VOLUME     = 2,
    CEA_ESPEAK_PARAM_PITCH      = 3,
    CEA_ESPEAK_ERR_OK           = 0
};

struct CeaEspeakVoice {
    const char* name;
    const char* languages;
    const char* identifier;
    unsigned char gender;
    unsigned char age;
    unsigned char variant;
    unsigned char xx1;
    int score;
    void* spare;
};

typedef int (*EspeakSynthCb)(short* wav, int numsamples, void* events);
typedef int (*PfnEspeakInit)(int output, int buflength, const char* path, int options);
typedef void (*PfnEspeakSetCallback)(EspeakSynthCb cb);
typedef int (*PfnEspeakSynth)(const void* text, size_t size, unsigned int pos,
                              int pos_type, unsigned int end_pos, unsigned int flags,
                              unsigned int* unique_id, void* user_data);
typedef int (*PfnEspeakCancel)(void);
typedef int (*PfnEspeakSetParam)(int parameter, int value, int relative);
typedef int (*PfnEspeakSetVoice)(const char* name);
typedef const CeaEspeakVoice** (*PfnEspeakListVoices)(CeaEspeakVoice* voice_spec);
typedef int (*PfnEspeakTerminate)(void);

template <typename FnPtr, typename RawPtr>
static FnPtr CastSym(RawPtr raw) {
    FnPtr fn = 0;
    memcpy(&fn, &raw, sizeof(fn));
    return fn;
}

class EspeakTtsBackend : public CeaTtsBackend {
public:
    EspeakTtsBackend()
        : initialized_(false),
          speaking_(false),
          cancel_flag_(0),
          rate_(50),
          volume_(80),
          pitch_(50),
          voice_(0),
          sample_rate_(22050U),
          voices_loaded_(false),
          cb_(0),
          p_init_(0),
          p_set_cb_(0),
          p_synth_(0),
          p_cancel_(0),
          p_set_param_(0),
          p_set_voice_(0),
          p_list_voices_(0),
          p_terminate_(0),
          pcm_out_(0),
          pcm_cap_(0),
          pcm_len_(0),
          pcm_mode_(false)
#if defined(_WIN32_WCE)
          , dll_(0),
          worker_(0),
          wake_evt_(0),
          exit_flag_(0),
          utter_samples_(0),
          pending_mark_(0)
#elif defined(CEA_HOST_DLOPEN_ESPEAK)
          , dl_(0)
#endif
    {
#if defined(_WIN32_WCE)
        InitializeCriticalSection(&job_cs_);
#endif
    }

    virtual ~EspeakTtsBackend() {
        Shutdown();
#if defined(_WIN32_WCE)
        DeleteCriticalSection(&job_cs_);
#endif
    }

    virtual const char* GetBackendName() const {
        return "espeak-ng";
    }

    virtual bool Initialize(const char* data_path) {
        if (initialized_) {
            return true;
        }
        if (!LoadLibraryAndSymbols()) {
            return false;
        }

        std::string full_data = FindFullDataPath(data_path);
        std::string parent_data = StripEspeakDataSuffix(full_data);
        const char* dp = parent_data.empty() ? 0 : parent_data.c_str();

#if defined(_WIN32_WCE)
        cea_ce_log("ESPEAK", dp ? (std::string("espeak_Initialize parent=") + dp).c_str()
                                : "espeak_Initialize parent=<null>");
#endif
        g_active_instance_ = this;
        int sr = p_init_(CEA_ESPEAK_OUTPUT_RETRIEVAL, 200, dp, 0);
#if defined(_WIN32_WCE)
        cea_ce_log_int("ESPEAK", "espeak_Initialize(parent) returned ", (long)sr);
#endif
        if (sr <= 0 && !full_data.empty() && full_data != parent_data) {
#if defined(_WIN32_WCE)
            cea_ce_log("ESPEAK", (std::string("Retrying espeak_Initialize full=") + full_data).c_str());
#endif
            sr = p_init_(CEA_ESPEAK_OUTPUT_RETRIEVAL, 200, full_data.c_str(), 0);
#if defined(_WIN32_WCE)
            cea_ce_log_int("ESPEAK", "espeak_Initialize(full) returned ", (long)sr);
#endif
        }
        if (sr <= 0) {
            UnloadLibrary();
            return false;
        }
        sample_rate_ = (cea_u32)sr;
        p_set_cb_(StaticSynthCallback);

        voices_loaded_ = false;
        voice_names_.clear();
#if !defined(_WIN32_WCE)
        EnsureVoicesLoaded();
#endif
        ApplyParameters();

#if defined(_WIN32_WCE)
        exit_flag_ = 0;
        wake_evt_ = CreateEventW(0, FALSE, FALSE, 0);
        if (wake_evt_ != 0) {
            DWORD tid = 0;
            worker_ = CreateThread(0, 0, WorkerThreadProc, this, 0, &tid);
        }
        cea_ce_log_int("ESPEAK", "Worker thread created=", worker_ != 0 ? 1L : 0L);
#endif
        initialized_ = true;
        return true;
    }

    virtual void Shutdown() {
        if (!initialized_) {
            return;
        }
        Stop();
#if defined(_WIN32_WCE)
        exit_flag_ = 1;
        if (wake_evt_ != 0) {
            SetEvent(wake_evt_);
        }
        if (worker_ != 0) {
            WaitForSingleObject(worker_, 2000);
            CloseHandle(worker_);
            worker_ = 0;
        }
        if (wake_evt_ != 0) {
            CloseHandle(wake_evt_);
            wake_evt_ = 0;
        }
        player_.Close();
#endif
        if (p_terminate_ != 0) {
            p_terminate_();
        }
        if (g_active_instance_ == this) {
            g_active_instance_ = 0;
        }
        UnloadLibrary();
        voice_names_.clear();
        voices_loaded_ = false;
        initialized_ = false;
    }

    virtual size_t SynthesizePcm(const cea_wch* text,
                                 cea_u32 flags,
                                 cea_i16* out_pcm,
                                 size_t max_samples,
                                 cea_u32* out_sample_rate) {
        CEA_UNUSED(flags);
        if (!initialized_ || text == 0 || out_pcm == 0 || max_samples == 0 || p_synth_ == 0) {
            return 0;
        }
        std::string utf8 = wto_utf8(text);
        if (utf8.empty()) {
            return 0;
        }

        g_active_instance_ = this;
        cancel_flag_ = 0;
        pcm_out_ = out_pcm;
        pcm_cap_ = max_samples;
        pcm_len_ = 0;
        pcm_mode_ = true;

        p_synth_(utf8.c_str(), utf8.size() + 1U, 0, 1, 0,
                 CEA_ESPEAK_CHARS_UTF8 | CEA_ESPEAK_ENDPAUSE, 0, 0);

        size_t got = pcm_len_;
        pcm_mode_ = false;
        pcm_out_ = 0;
        pcm_cap_ = 0;
        if (out_sample_rate != 0) {
            *out_sample_rate = sample_rate_;
        }
        return got;
    }

    virtual bool SpeakAsync(const cea_wch* text,
                            cea_u32 flags,
                            cea_u32 index_mark_id) {
        CEA_UNUSED(flags);
        if (!initialized_ || text == 0 || p_synth_ == 0) {
            return false;
        }
        std::string utf8 = wto_utf8(text);
        if (utf8.empty()) {
            return false;
        }

#if defined(_WIN32_WCE)
        if (worker_ != 0 && wake_evt_ != 0) {
            EnterCriticalSection(&job_cs_);
            pending_utf8_ = utf8;
            pending_mark_ = index_mark_id;
            cancel_flag_ = 0;
            speaking_ = true;
            LeaveCriticalSection(&job_cs_);
            SetEvent(wake_evt_);
            return true;
        }
#endif
        /* Fallback synchronous path */
        g_active_instance_ = this;
        cancel_flag_ = 0;
        speaking_ = true;
        pcm_mode_ = false;
        p_synth_(utf8.c_str(), utf8.size() + 1U, 0, 1, 0,
                 CEA_ESPEAK_CHARS_UTF8 | CEA_ESPEAK_ENDPAUSE, 0, 0);
        speaking_ = false;
        if (cb_ != 0 && index_mark_id != 0) {
            cb_->OnIndexMark(index_mark_id, true);
        }
        return true;
    }

    virtual void Stop() {
        cancel_flag_ = 1;
        if (p_cancel_ != 0) {
            p_cancel_();
        }
#if defined(_WIN32_WCE)
        player_.Stop();
#endif
        speaking_ = false;
    }

    virtual bool SetRate(cea_i32 rate_0_100) {
        if (rate_0_100 < 0 || rate_0_100 > 100) return false;
        rate_ = rate_0_100;
        if (initialized_ && p_set_param_ != 0) {
            int wpm = 80 + (rate_ * 370) / 100;
            p_set_param_(CEA_ESPEAK_PARAM_RATE, wpm, 0);
        }
        return true;
    }

    virtual bool SetVolume(cea_i32 vol_0_100) {
        if (vol_0_100 < 0 || vol_0_100 > 100) return false;
        volume_ = vol_0_100;
        if (initialized_ && p_set_param_ != 0) {
            int vol = (volume_ * 200) / 100;
            p_set_param_(CEA_ESPEAK_PARAM_VOLUME, vol, 0);
        }
        return true;
    }

    virtual bool SetPitch(cea_i32 pitch_0_100) {
        if (pitch_0_100 < 0 || pitch_0_100 > 100) return false;
        pitch_ = pitch_0_100;
        if (initialized_ && p_set_param_ != 0) {
            int p = (pitch_ * 99) / 100;
            p_set_param_(CEA_ESPEAK_PARAM_PITCH, p, 0);
        }
        return true;
    }

    virtual cea_i32 GetVoiceCount() const {
        EnsureVoicesLoaded();
        return voice_names_.empty() ? 1 : (cea_i32)voice_names_.size();
    }

    virtual const char* GetVoiceName(cea_i32 index) const {
        EnsureVoicesLoaded();
        if (voice_names_.empty()) {
            return (index == 0) ? "en" : 0;
        }
        if (index < 0 || (size_t)index >= voice_names_.size()) {
            return 0;
        }
        return voice_names_[(size_t)index].c_str();
    }

    virtual bool SetVoice(cea_i32 index) {
        EnsureVoicesLoaded();
        if (voice_names_.empty()) {
            if (index != 0) return false;
            voice_ = 0;
            return initialized_ && p_set_voice_ != 0 && (p_set_voice_("en") == CEA_ESPEAK_ERR_OK);
        }
        if (index < 0 || (size_t)index >= voice_names_.size()) {
            return false;
        }
        voice_ = index;
        if (initialized_ && p_set_voice_ != 0) {
            return p_set_voice_(voice_names_[(size_t)index].c_str()) == CEA_ESPEAK_ERR_OK;
        }
        return true;
    }

    virtual bool IsSpeaking() const {
        return speaking_;
    }

    virtual void SetCallback(CeaTtsCallback* cb) {
        cb_ = cb;
    }

private:
    static EspeakTtsBackend* g_active_instance_;

    static int StaticSynthCallback(short* wav, int numsamples, void* events) {
        CEA_UNUSED(events);
        EspeakTtsBackend* self = g_active_instance_;
        if (self == 0) {
            return 1;
        }
        return self->HandleSynthChunk(wav, numsamples);
    }

    int HandleSynthChunk(const short* wav, int numsamples) {
        if (cancel_flag_ != 0) {
            return 1; /* abort synthesis immediately */
        }
        if (wav == 0 || numsamples <= 0) {
            return 0;
        }
        if (pcm_mode_) {
            if (pcm_out_ == 0 || pcm_len_ >= pcm_cap_) {
                return 1;
            }
            size_t take = (size_t)numsamples;
            if (take > pcm_cap_ - pcm_len_) {
                take = pcm_cap_ - pcm_len_;
            }
            memcpy(pcm_out_ + pcm_len_, wav, take * sizeof(cea_i16));
            pcm_len_ += take;
            return 0;
        }
#if defined(_WIN32_WCE)
        utter_samples_ += (size_t)numsamples;
        player_.PlayPcm((const cea_i16*)wav, (size_t)numsamples, sample_rate_);
#endif
        return 0;
    }

#if defined(_WIN32_WCE)
    static DWORD WINAPI WorkerThreadProc(LPVOID param) {
        EspeakTtsBackend* self = (EspeakTtsBackend*)param;
        for (;;) {
            WaitForSingleObject(self->wake_evt_, INFINITE);
            if (self->exit_flag_ != 0) {
                break;
            }
            std::string text;
            cea_u32 mark = 0;
            EnterCriticalSection(&self->job_cs_);
            text = self->pending_utf8_;
            mark = self->pending_mark_;
            self->pending_utf8_.clear();
            self->pending_mark_ = 0;
            LeaveCriticalSection(&self->job_cs_);

            if (text.empty()) {
                continue;
            }
            self->pcm_mode_ = false;
            self->utter_samples_ = 0;
            g_active_instance_ = self;
            cea_ce_log("ESPEAK", (std::string("Worker synth start: ") + text).c_str());
            int rc = self->p_synth_(text.c_str(), text.size() + 1U, 0, 1, 0,
                                    CEA_ESPEAK_CHARS_UTF8 | CEA_ESPEAK_ENDPAUSE, 0, 0);
            cea_ce_log_int("ESPEAK", "Worker synth rc=", (long)rc);
            cea_ce_log_int("ESPEAK", "Worker synth total samples=", (long)self->utter_samples_);
            if (self->cancel_flag_ == 0) {
                self->player_.Drain(3000U);
            }
            self->speaking_ = false;
            if (self->cb_ != 0 && mark != 0) {
                self->cb_->OnIndexMark(mark, true);
            }
        }
        return 0;
    }
#endif

    void ApplyParameters() {
        SetRate(rate_);
        SetVolume(volume_);
        SetPitch(pitch_);
        if (p_set_voice_ != 0) {
            int rc = p_set_voice_("en");
#if defined(_WIN32_WCE)
            cea_ce_log_int("ESPEAK", "SetVoiceByName(en) rc=", (long)rc);
#else
            CEA_UNUSED(rc);
#endif
        }
    }

    void EnsureVoicesLoaded() const {
        if (voices_loaded_) {
            return;
        }
        voices_loaded_ = true;
        voice_names_.clear();
        if (p_list_voices_ == 0) {
            return;
        }
        const CeaEspeakVoice** list = p_list_voices_(0);
        if (list == 0) {
            return;
        }
        for (size_t i = 0; list[i] != 0; ++i) {
            if (list[i]->name != 0 && list[i]->name[0] != '\0') {
                voice_names_.push_back(std::string(list[i]->name));
            }
        }
    }

    static char AsciiLowerChar(char c) {
        if (c >= 'A' && c <= 'Z') {
            return (char)(c + ('a' - 'A'));
        }
        return c;
    }

    static std::string StripEspeakDataSuffix(const std::string& path) {
        std::string s = path;
        while (!s.empty() && (s[s.size() - 1] == '/' || s[s.size() - 1] == '\\')) {
            s.resize(s.size() - 1);
        }
        const char* suffix = "espeak-ng-data";
        const size_t slen = 14;
        if (s.size() >= slen) {
            size_t start = s.size() - slen;
            bool match = (start == 0 || s[start - 1] == '/' || s[start - 1] == '\\');
            for (size_t i = 0; match && i < slen; ++i) {
                if (AsciiLowerChar(s[start + i]) != suffix[i]) {
                    match = false;
                }
            }
            if (match) {
                s.resize(start);
                while (!s.empty() && (s[s.size() - 1] == '/' || s[s.size() - 1] == '\\')) {
                    s.resize(s.size() - 1);
                }
            }
        }
        return s;
    }

    std::string FindFullDataPath(const char* explicit_path) {
        if (explicit_path != 0 && explicit_path[0] != '\0') {
            return std::string(explicit_path);
        }
#if defined(_WIN32_WCE)
        const wchar_t* candidates[4];
        wchar_t exe_dir[MAX_PATH];
        wchar_t local_data[MAX_PATH];
        DWORD len = GetModuleFileNameW(0, exe_dir, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            for (DWORD i = len; i > 0; --i) {
                if (exe_dir[i - 1] == L'\\' || exe_dir[i - 1] == L'/') {
                    exe_dir[i - 1] = 0;
                    break;
                }
            }
            cea_wcpy(local_data, MAX_PATH, exe_dir);
            cea_wcat(local_data, MAX_PATH, L"\\espeak-ng-data");
            candidates[0] = local_data;
        } else {
            candidates[0] = L"\\Windows\\CEAccess\\espeak-ng-data";
        }
        candidates[1] = L"\\Windows\\CEAccess\\espeak-ng-data";
        candidates[2] = L"\\Storage Card\\CEAccess\\espeak-ng-data";
        candidates[3] = L"\\Storage Card\\espeak-ng-data";

        for (size_t i = 0; i < 4; ++i) {
            DWORD attr = GetFileAttributesW(candidates[i]);
            if (attr != 0xFFFFFFFFUL && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                cea_ce_log_wstr("ESPEAK", "Found data dir: ", candidates[i]);
                return wto_utf8(candidates[i]);
            }
        }
        cea_ce_log("ESPEAK", "Data dir not found; using default \\Windows\\CEAccess\\espeak-ng-data");
        return std::string("\\Windows\\CEAccess\\espeak-ng-data");
#elif defined(CEA_HOST_DLOPEN_ESPEAK)
        return std::string("/opt/homebrew/share/espeak-ng-data");
#else
        return std::string();
#endif
    }

    bool LoadLibraryAndSymbols() {
#if defined(_WIN32_WCE)
        wchar_t exe_dir[MAX_PATH];
        wchar_t local_dll[MAX_PATH];
        DWORD len = GetModuleFileNameW(0, exe_dir, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            for (DWORD i = len; i > 0; --i) {
                if (exe_dir[i - 1] == L'\\' || exe_dir[i - 1] == L'/') {
                    exe_dir[i - 1] = 0;
                    break;
                }
            }
            cea_wcpy(local_dll, MAX_PATH, exe_dir);
            cea_wcat(local_dll, MAX_PATH, L"\\espeak-ng.dll");
            dll_ = LoadLibraryW(local_dll);
            cea_ce_log_wstr("ESPEAK", "LoadLibrary local: ", local_dll);
            if (dll_ == 0) {
                cea_ce_log_int("ESPEAK", "LoadLibrary local FAILED err=", (long)GetLastError());
            }
        }
        if (dll_ == 0) {
            dll_ = LoadLibraryW(L"\\Windows\\espeak-ng.dll");
        }
        if (dll_ == 0) {
            dll_ = LoadLibraryW(L"\\Storage Card\\CEAccess\\espeak-ng.dll");
        }
        if (dll_ == 0) {
            dll_ = LoadLibraryW(L"espeak-ng.dll");
        }
        if (dll_ == 0) {
            cea_ce_log_int("ESPEAK", "All LoadLibrary attempts FAILED err=", (long)GetLastError());
            return false;
        }
        p_init_        = CastSym<PfnEspeakInit>(GetProcAddressW(dll_, L"espeak_Initialize"));
        p_set_cb_      = CastSym<PfnEspeakSetCallback>(GetProcAddressW(dll_, L"espeak_SetSynthCallback"));
        p_synth_       = CastSym<PfnEspeakSynth>(GetProcAddressW(dll_, L"espeak_Synth"));
        p_cancel_      = CastSym<PfnEspeakCancel>(GetProcAddressW(dll_, L"espeak_Cancel"));
        p_set_param_   = CastSym<PfnEspeakSetParam>(GetProcAddressW(dll_, L"espeak_SetParameter"));
        p_set_voice_   = CastSym<PfnEspeakSetVoice>(GetProcAddressW(dll_, L"espeak_SetVoiceByName"));
        p_list_voices_ = CastSym<PfnEspeakListVoices>(GetProcAddressW(dll_, L"espeak_ListVoices"));
        p_terminate_   = CastSym<PfnEspeakTerminate>(GetProcAddressW(dll_, L"espeak_Terminate"));
        cea_ce_log_int("ESPEAK", "Symbols resolved ok=",
                       (p_init_ != 0 && p_set_cb_ != 0 && p_synth_ != 0) ? 1L : 0L);
#elif defined(CEA_HOST_DLOPEN_ESPEAK)
        const char* names[] = {
            "/opt/homebrew/lib/libespeak-ng.dylib",
            "libespeak-ng.dylib",
            "libespeak-ng.so.1",
            "libespeak-ng.so"
        };
        for (size_t i = 0; i < CEA_ARRAY_COUNT(names); ++i) {
            dl_ = dlopen(names[i], RTLD_LAZY);
            if (dl_ != 0) break;
        }
        if (dl_ == 0) {
            return false;
        }
        p_init_        = CastSym<PfnEspeakInit>(dlsym(dl_, "espeak_Initialize"));
        p_set_cb_      = CastSym<PfnEspeakSetCallback>(dlsym(dl_, "espeak_SetSynthCallback"));
        p_synth_       = CastSym<PfnEspeakSynth>(dlsym(dl_, "espeak_Synth"));
        p_cancel_      = CastSym<PfnEspeakCancel>(dlsym(dl_, "espeak_Cancel"));
        p_set_param_   = CastSym<PfnEspeakSetParam>(dlsym(dl_, "espeak_SetParameter"));
        p_set_voice_   = CastSym<PfnEspeakSetVoice>(dlsym(dl_, "espeak_SetVoiceByName"));
        p_list_voices_ = CastSym<PfnEspeakListVoices>(dlsym(dl_, "espeak_ListVoices"));
        p_terminate_   = CastSym<PfnEspeakTerminate>(dlsym(dl_, "espeak_Terminate"));
#else
        return false;
#endif
        if (p_init_ == 0 || p_set_cb_ == 0 || p_synth_ == 0) {
            UnloadLibrary();
            return false;
        }
        return true;
    }

    void UnloadLibrary() {
#if defined(_WIN32_WCE)
        if (dll_ != 0) {
            FreeLibrary(dll_);
            dll_ = 0;
        }
#elif defined(CEA_HOST_DLOPEN_ESPEAK)
        if (dl_ != 0) {
            dlclose(dl_);
            dl_ = 0;
        }
#endif
        p_init_ = 0;
        p_set_cb_ = 0;
        p_synth_ = 0;
        p_cancel_ = 0;
        p_set_param_ = 0;
        p_set_voice_ = 0;
        p_list_voices_ = 0;
        p_terminate_ = 0;
    }

    bool initialized_;
    volatile bool speaking_;
    volatile int cancel_flag_;
    cea_i32 rate_;
    cea_i32 volume_;
    cea_i32 pitch_;
    cea_i32 voice_;
    cea_u32 sample_rate_;
    mutable bool voices_loaded_;
    mutable std::vector<std::string> voice_names_;
    CeaTtsCallback* cb_;

    PfnEspeakInit        p_init_;
    PfnEspeakSetCallback p_set_cb_;
    PfnEspeakSynth       p_synth_;
    PfnEspeakCancel      p_cancel_;
    PfnEspeakSetParam    p_set_param_;
    PfnEspeakSetVoice    p_set_voice_;
    PfnEspeakListVoices  p_list_voices_;
    PfnEspeakTerminate   p_terminate_;

    cea_i16* pcm_out_;
    size_t pcm_cap_;
    size_t pcm_len_;
    bool pcm_mode_;

#if defined(_WIN32_WCE)
    HMODULE dll_;
    WavePlayer player_;
    HANDLE worker_;
    HANDLE wake_evt_;
    volatile int exit_flag_;
    size_t utter_samples_;
    CRITICAL_SECTION job_cs_;
    std::string pending_utf8_;
    cea_u32 pending_mark_;
#elif defined(CEA_HOST_DLOPEN_ESPEAK)
    void* dl_;
#endif
};

EspeakTtsBackend* EspeakTtsBackend::g_active_instance_ = 0;

CeaTtsBackend* CreateEspeakTtsBackend() {
    return new EspeakTtsBackend();
}

} /* namespace cea */
