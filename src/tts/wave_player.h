#ifndef CEA_WAVE_PLAYER_H
#define CEA_WAVE_PLAYER_H

/*
 * Low-latency 16-bit mono PCM audio player for Windows CE (waveOut).
 */

#include "cea/cea_types.h"

#if defined(_WIN32_WCE)
#include <windows.h>
#include <mmsystem.h>
#endif

namespace cea {

class WavePlayer {
public:
    WavePlayer();
    ~WavePlayer();

    bool Open(cea_u32 sample_rate);
    bool PlayPcm(const cea_i16* samples, size_t count, cea_u32 sample_rate);
    void Drain(cea_u32 timeout_ms = 2000U);
    void Stop();
    void Close();

private:
#if defined(_WIN32_WCE)
    void CloseLocked();
    int FindFreeBufferLocked();

    enum { kNumBuffers = 4 };
    HWAVEOUT hwave_;
    cea_u32 sample_rate_;
    int next_idx_;
    WAVEHDR hdrs_[kNumBuffers];
    cea_u8* bufs_[kNumBuffers];
    CRITICAL_SECTION cs_;
#endif
};

} /* namespace cea */

#endif /* CEA_WAVE_PLAYER_H */
