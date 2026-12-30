#ifndef CEA_TTS_PROTO_H
#define CEA_TTS_PROTO_H

/*
 * Out-of-process TTS server protocol and pluggable backend interface.
 */

#include "cea/cea_types.h"
#include "cea/cea_string.h"

#define CEA_TTS_WNDCLASS_A   "CEAccessTtsServerWnd"
#define CEA_TTS_WNDTITLE_A   "CEAccess TTS Server"
#define CEA_TTS_MUTEX_NAME_A "CEAccessTtsServerMutex"

/* WM_COPYDATA dwData selector */
#define CEA_TTS_COPYDATA_SPEAK 0x43454101UL

/* Control messages sent to hidden server window (WM_APP + N) */
#ifndef WM_APP
#define WM_APP 0x8000
#endif

#define CEA_TTS_MSG_STOP              (WM_APP + 1)
#define CEA_TTS_MSG_PAUSE             (WM_APP + 2)
#define CEA_TTS_MSG_RESUME            (WM_APP + 3)
#define CEA_TTS_MSG_SET_RATE          (WM_APP + 4)  /* wParam: rate [0..100] */
#define CEA_TTS_MSG_SET_VOLUME        (WM_APP + 5)  /* wParam: volume [0..100] */
#define CEA_TTS_MSG_SET_PITCH         (WM_APP + 6)  /* wParam: pitch [0..100] */
#define CEA_TTS_MSG_SET_VOICE         (WM_APP + 7)  /* wParam: voice index */
#define CEA_TTS_MSG_GET_STATUS        (WM_APP + 8)  /* returns bitmask */
#define CEA_TTS_MSG_SET_CALLBACK_HWND (WM_APP + 9)  /* wParam: HWND */
#define CEA_TTS_MSG_SHUTDOWN          (WM_APP + 10)

/* Events posted back to callback HWND */
#define CEA_TTS_EVT_INDEX_MARK        (WM_APP + 20) /* wParam: mark_id, lParam: 0=done */

/* CeaTtsSpeakPacket flags */
#define CEA_TTS_FLAG_NONE         0x0000U
#define CEA_TTS_FLAG_INTERRUPT    0x0001U
#define CEA_TTS_FLAG_SPELL        0x0002U
#define CEA_TTS_FLAG_PHONETIC     0x0004U
#define CEA_TTS_FLAG_SYNTH_TO_WAV 0x0008U

/* Status bitmask returned by CEA_TTS_MSG_GET_STATUS */
#define CEA_TTS_STATUS_READY    0x0001U
#define CEA_TTS_STATUS_SPEAKING 0x0002U
#define CEA_TTS_STATUS_PAUSED   0x0004U

#define CEA_TTS_MAX_PACKET_CHARS 2048U

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CeaTtsSpeakPacket {
    cea_u32 version;       /* CEA_PROTOCOL_VERSION */
    cea_u32 flags;         /* CEA_TTS_FLAG_* */
    cea_u32 index_mark_id; /* echoed via CEA_TTS_EVT_INDEX_MARK when complete */
    cea_u32 text_len;      /* number of cea_wch code units (excluding NUL) */
    cea_wch text[1];       /* variable-length NUL-terminated UTF-16 text */
} CeaTtsSpeakPacket;

static CEA_INLINE CEA_MAYBE_UNUSED size_t cea_tts_packet_size(cea_u32 text_len) {
    return offsetof(CeaTtsSpeakPacket, text) + (size_t)(text_len + 1U) * sizeof(cea_wch);
}

#ifdef __cplusplus
}

namespace cea {

/*
 * Callback invoked by a TTS backend when an index mark is reached or
 * an utterance finishes.
 */
class CeaTtsCallback {
public:
    virtual ~CeaTtsCallback() {}
    virtual void OnIndexMark(cea_u32 mark_id, bool finished) = 0;
};

/*
 * Abstract pluggable TTS synthesizer backend.
 */
class CeaTtsBackend {
public:
    virtual ~CeaTtsBackend() {}

    virtual const char* GetBackendName() const = 0;
    virtual bool Initialize(const char* data_path) = 0;
    virtual void Shutdown() = 0;

    /*
     * Synchronous PCM synthesis (16-bit signed mono little-endian).
     * Returns number of samples written (0 if unsupported or failed).
     */
    virtual size_t SynthesizePcm(const cea_wch* text,
                                 cea_u32 flags,
                                 cea_i16* out_pcm,
                                 size_t max_samples,
                                 cea_u32* out_sample_rate) = 0;

    virtual bool SpeakAsync(const cea_wch* text,
                            cea_u32 flags,
                            cea_u32 index_mark_id) = 0;
    virtual void Stop() = 0;
    virtual void Pause() {}
    virtual void Resume() {}

    virtual bool SetRate(cea_i32 rate_0_100) = 0;
    virtual bool SetVolume(cea_i32 vol_0_100) = 0;
    virtual bool SetPitch(cea_i32 pitch_0_100) = 0;

    virtual cea_i32 GetVoiceCount() const = 0;
    virtual const char* GetVoiceName(cea_i32 index) const = 0;
    virtual bool SetVoice(cea_i32 index) = 0;

    virtual bool IsSpeaking() const = 0;
    virtual void SetCallback(CeaTtsCallback* cb) = 0;
};

/* Factory helpers for built-in backends */
CeaTtsBackend* CreateMockTtsBackend();
CeaTtsBackend* CreateEspeakTtsBackend();
CeaTtsBackend* CreateSapiTtsBackend();

} /* namespace cea */

#endif /* __cplusplus */

#endif /* CEA_TTS_PROTO_H */
