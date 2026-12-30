#include "cea/cea_tts_proto.h"
#include <string.h>

namespace cea {

/*
 * Deterministic mock TTS backend for host unit tests and bring-up.
 * Generates a short synthetic marker tone in SynthesizePcm and immediately
 * delivers index-mark completion callbacks.
 */
class MockTtsBackend : public CeaTtsBackend {
public:
    MockTtsBackend()
        : initialized_(false),
          speaking_(false),
          rate_(50),
          volume_(80),
          pitch_(50),
          voice_(0),
          last_mark_(0),
          cb_(0) {}

    virtual const char* GetBackendName() const {
        return "mock";
    }

    virtual bool Initialize(const char* data_path) {
        CEA_UNUSED(data_path);
        initialized_ = true;
        return true;
    }

    virtual void Shutdown() {
        speaking_ = false;
        initialized_ = false;
    }

    virtual size_t SynthesizePcm(const cea_wch* text,
                                 cea_u32 flags,
                                 cea_i16* out_pcm,
                                 size_t max_samples,
                                 cea_u32* out_sample_rate) {
        CEA_UNUSED(flags);
        if (!initialized_ || text == 0 || out_pcm == 0 || max_samples == 0) {
            return 0;
        }
        size_t len = cea_wlen(text);
        size_t samples = len * 16U;
        if (samples > max_samples) {
            samples = max_samples;
        }
        if (out_sample_rate != 0) {
            *out_sample_rate = 16000U;
        }
        for (size_t i = 0; i < samples; ++i) {
            out_pcm[i] = (cea_i16)((i & 32U) ? 1000 : -1000);
        }
        return samples;
    }

    virtual bool SpeakAsync(const cea_wch* text,
                            cea_u32 flags,
                            cea_u32 index_mark_id) {
        CEA_UNUSED(flags);
        if (!initialized_ || text == 0) {
            return false;
        }
        last_text_ = WString(text);
        last_mark_ = index_mark_id;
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
        return (index == 0) ? "Mock Default" : 0;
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
    cea_u32 last_mark_;
    WString last_text_;
    CeaTtsCallback* cb_;
};

CeaTtsBackend* CreateMockTtsBackend() {
    return new MockTtsBackend();
}

} /* namespace cea */
