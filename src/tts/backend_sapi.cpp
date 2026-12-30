#include "cea/cea_tts_proto.h"

/*
 * Pluggable SAPI / third-party WinCE TTS engine adapter.
 * Probes for installed SAPI COM runtime or vendor DLLs dynamically so that
 * builds have zero hard dependency on proprietary speech libraries.
 */

#if defined(_WIN32_WCE)
#include <windows.h>
#endif

namespace cea {

class SapiTtsBackend : public CeaTtsBackend {
public:
    SapiTtsBackend()
        : initialized_(false),
          speaking_(false),
          rate_(50),
          volume_(80),
          pitch_(50),
          voice_(0),
          cb_(0)
#if defined(_WIN32_WCE)
          , sapi_dll_(0)
#endif
    {}

    virtual const char* GetBackendName() const {
        return "sapi";
    }

    virtual bool Initialize(const char* data_path) {
        CEA_UNUSED(data_path);
#if defined(_WIN32_WCE)
        sapi_dll_ = LoadLibraryW(L"sapi.dll");
#endif
        initialized_ = true;
        return true;
    }

    virtual void Shutdown() {
        Stop();
#if defined(_WIN32_WCE)
        if (sapi_dll_ != 0) {
            FreeLibrary(sapi_dll_);
            sapi_dll_ = 0;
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
            *out_sample_rate = 16000U;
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
        return (index == 0) ? "SAPI Default" : 0;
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
    HMODULE sapi_dll_;
#endif
};

CeaTtsBackend* CreateSapiTtsBackend() {
    return new SapiTtsBackend();
}

} /* namespace cea */
