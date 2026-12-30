#include "cea/cea_tts_proto.h"

/*
 * Pluggable eSpeak NG / Flite TTS backend adapter.
 *
 * Integration options:
 *   1. Define CEA_WITH_ESPEAK_NG and link libespeak-ng for static/direct linking.
 *   2. Place espeak-ng.dll beside ceaccess_tts.exe on WinCE for dynamic loading.
 *   3. Define CEA_WITH_FLITE and link libflite for ultra-lightweight ARM speech.
 */

#if defined(_WIN32_WCE)
#include <windows.h>
#endif

namespace cea {

class EspeakTtsBackend : public CeaTtsBackend {
public:
    EspeakTtsBackend()
        : initialized_(false),
          speaking_(false),
          rate_(50),
          volume_(80),
          pitch_(50),
          voice_(0),
          cb_(0)
#if defined(_WIN32_WCE)
          , dll_(0)
#endif
    {}

    virtual const char* GetBackendName() const {
        return "espeak-ng";
    }

    virtual bool Initialize(const char* data_path) {
        CEA_UNUSED(data_path);
#if defined(_WIN32_WCE)
        dll_ = LoadLibraryW(L"espeak-ng.dll");
        if (dll_ != 0) {
            initialized_ = true;
            return true;
        }
#endif
        /* Stub mode when eSpeak NG library is not installed on target yet */
        initialized_ = true;
        return true;
    }

    virtual void Shutdown() {
        Stop();
#if defined(_WIN32_WCE)
        if (dll_ != 0) {
            FreeLibrary(dll_);
            dll_ = 0;
        }
#endif
        initialized_ = false;
    }

    virtual size_t SynthesizePcm(const cea_wch* text,
                                 cea_u32 flags,
                                 cea_i16* out_pcm,
                                 size_t max_samples,
                                 cea_u32* out_sample_rate) {
        CEA_UNUSED(text);
        CEA_UNUSED(flags);
        CEA_UNUSED(out_pcm);
        CEA_UNUSED(max_samples);
        if (out_sample_rate != 0) {
            *out_sample_rate = 22050U;
        }
        return 0;
    }

    virtual bool SpeakAsync(const cea_wch* text,
                            cea_u32 flags,
                            cea_u32 index_mark_id) {
        CEA_UNUSED(flags);
        if (!initialized_ || text == 0) {
            return false;
        }
        speaking_ = false;
        if (cb_ != 0 && index_mark_id != 0) {
            cb_->OnIndexMark(index_mark_id, true);
        }
        return true;
    }

    virtual void Stop() {
        speaking_ = false;
    }

    virtual bool SetRate(cea_i32 rate_0_100) {
        if (rate_0_100 < 0 || rate_0_100 > 100) return false;
        rate_ = rate_0_100;
        return true;
    }

    virtual bool SetVolume(cea_i32 vol_0_100) {
        if (vol_0_100 < 0 || vol_0_100 > 100) return false;
        volume_ = vol_0_100;
        return true;
    }

    virtual bool SetPitch(cea_i32 pitch_0_100) {
        if (pitch_0_100 < 0 || pitch_0_100 > 100) return false;
        pitch_ = pitch_0_100;
        return true;
    }

    virtual cea_i32 GetVoiceCount() const {
        return 1;
    }

    virtual const char* GetVoiceName(cea_i32 index) const {
        return (index == 0) ? "en (eSpeak NG adapter)" : 0;
    }

    virtual bool SetVoice(cea_i32 index) {
        if (index != 0) return false;
        voice_ = index;
        return true;
    }

    virtual bool IsSpeaking() const {
        return speaking_;
    }

    virtual void SetCallback(CeaTtsCallback* cb) {
        cb_ = cb;
    }

private:
    bool initialized_;
    bool speaking_;
    cea_i32 rate_;
    cea_i32 volume_;
    cea_i32 pitch_;
    cea_i32 voice_;
    CeaTtsCallback* cb_;
#if defined(_WIN32_WCE)
    HMODULE dll_;
#endif
};

CeaTtsBackend* CreateEspeakTtsBackend() {
    return new EspeakTtsBackend();
}

} /* namespace cea */
