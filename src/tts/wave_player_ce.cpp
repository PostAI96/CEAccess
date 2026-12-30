#include "wave_player.h"
#include <string.h>

#if defined(_WIN32_WCE)

#include "../pal/ce_debug_log.h"

namespace cea {

WavePlayer::WavePlayer()
    : hwave_(0),
      sample_rate_(0),
      next_idx_(0) {
    memset(hdrs_, 0, sizeof(hdrs_));
    memset(bufs_, 0, sizeof(bufs_));
    InitializeCriticalSection(&cs_);
}

WavePlayer::~WavePlayer() {
    Close();
    DeleteCriticalSection(&cs_);
}

bool WavePlayer::Open(cea_u32 sample_rate) {
    if (sample_rate == 0) {
        return false;
    }
    EnterCriticalSection(&cs_);
    if (hwave_ != 0 && sample_rate_ == sample_rate) {
        LeaveCriticalSection(&cs_);
        return true;
    }
    CloseLocked();

    WAVEFORMATEX wfx;
    memset(&wfx, 0, sizeof(wfx));
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 1;
    wfx.nSamplesPerSec = sample_rate;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = 2;
    wfx.nAvgBytesPerSec = sample_rate * 2U;

    MMRESULT mm = waveOutOpen(&hwave_, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL);
    cea_ce_log_int("WAVEOUT", "waveOutOpen mm=", (long)mm);
    cea_ce_log_int("WAVEOUT", "waveOutOpen sample_rate=", (long)sample_rate);
    if (mm == MMSYSERR_NOERROR && hwave_ != 0) {
        sample_rate_ = sample_rate;
        LeaveCriticalSection(&cs_);
        return true;
    }
    hwave_ = 0;
    LeaveCriticalSection(&cs_);
    return false;
}

int WavePlayer::FindFreeBufferLocked() {
    for (int i = 0; i < kNumBuffers; ++i) {
        int idx = (next_idx_ + i) % kNumBuffers;
        if ((hdrs_[idx].dwFlags & WHDR_INQUEUE) == 0) {
            next_idx_ = (idx + 1) % kNumBuffers;
            return idx;
        }
    }
    return -1;
}

bool WavePlayer::PlayPcm(const cea_i16* samples, size_t count, cea_u32 sample_rate) {
    if (samples == 0 || count == 0) {
        return false;
    }
    if (!Open(sample_rate)) {
        return false;
    }

    int idx = -1;
    for (int attempt = 0; attempt < 200; ++attempt) {
        EnterCriticalSection(&cs_);
        if (hwave_ == 0) {
            LeaveCriticalSection(&cs_);
            return false;
        }
        idx = FindFreeBufferLocked();
        if (idx >= 0) {
            break;
        }
        LeaveCriticalSection(&cs_);
        Sleep(10);
    }
    if (idx < 0) {
        return false;
    }

    if (hdrs_[idx].dwFlags & WHDR_PREPARED) {
        waveOutUnprepareHeader(hwave_, &hdrs_[idx], sizeof(WAVEHDR));
    }
    if (bufs_[idx] != 0) {
        delete[] bufs_[idx];
        bufs_[idx] = 0;
    }

    size_t bytes = count * sizeof(cea_i16);
    bufs_[idx] = new cea_u8[bytes];
    memcpy(bufs_[idx], samples, bytes);

    memset(&hdrs_[idx], 0, sizeof(WAVEHDR));
    hdrs_[idx].lpData = (LPSTR)bufs_[idx];
    hdrs_[idx].dwBufferLength = (DWORD)bytes;

    MMRESULT mm = waveOutPrepareHeader(hwave_, &hdrs_[idx], sizeof(WAVEHDR));
    if (mm != MMSYSERR_NOERROR) {
        cea_ce_log_int("WAVEOUT", "waveOutPrepareHeader FAILED mm=", (long)mm);
    } else {
        mm = waveOutWrite(hwave_, &hdrs_[idx], sizeof(WAVEHDR));
        if (mm != MMSYSERR_NOERROR) {
            cea_ce_log_int("WAVEOUT", "waveOutWrite FAILED mm=", (long)mm);
        }
    }
    LeaveCriticalSection(&cs_);
    return mm == MMSYSERR_NOERROR;
}

void WavePlayer::Drain(cea_u32 timeout_ms) {
    DWORD start = GetTickCount();
    for (;;) {
        bool busy = false;
        EnterCriticalSection(&cs_);
        if (hwave_ != 0) {
            for (int i = 0; i < kNumBuffers; ++i) {
                if ((hdrs_[i].dwFlags & WHDR_INQUEUE) != 0) {
                    busy = true;
                    break;
                }
            }
        }
        LeaveCriticalSection(&cs_);
        if (!busy || (GetTickCount() - start) >= timeout_ms) {
            break;
        }
        Sleep(10);
    }
}

void WavePlayer::Stop() {
    EnterCriticalSection(&cs_);
    if (hwave_ != 0) {
        waveOutReset(hwave_);
        for (int i = 0; i < kNumBuffers; ++i) {
            if (hdrs_[i].dwFlags & WHDR_PREPARED) {
                waveOutUnprepareHeader(hwave_, &hdrs_[i], sizeof(WAVEHDR));
            }
            if (bufs_[i] != 0) {
                delete[] bufs_[i];
                bufs_[i] = 0;
            }
            memset(&hdrs_[i], 0, sizeof(hdrs_[i]));
        }
    }
    LeaveCriticalSection(&cs_);
}

void WavePlayer::Close() {
    EnterCriticalSection(&cs_);
    CloseLocked();
    LeaveCriticalSection(&cs_);
}

void WavePlayer::CloseLocked() {
    if (hwave_ != 0) {
        waveOutReset(hwave_);
        for (int i = 0; i < kNumBuffers; ++i) {
            if (hdrs_[i].dwFlags & WHDR_PREPARED) {
                waveOutUnprepareHeader(hwave_, &hdrs_[i], sizeof(WAVEHDR));
            }
            if (bufs_[i] != 0) {
                delete[] bufs_[i];
                bufs_[i] = 0;
            }
            memset(&hdrs_[i], 0, sizeof(hdrs_[i]));
        }
        waveOutClose(hwave_);
        hwave_ = 0;
        sample_rate_ = 0;
    }
}

} /* namespace cea */

#else

namespace cea {

WavePlayer::WavePlayer() {}
WavePlayer::~WavePlayer() {}
bool WavePlayer::Open(cea_u32 sample_rate) { CEA_UNUSED(sample_rate); return false; }
bool WavePlayer::PlayPcm(const cea_i16* samples, size_t count, cea_u32 sample_rate) {
    CEA_UNUSED(samples); CEA_UNUSED(count); CEA_UNUSED(sample_rate); return false;
}
void WavePlayer::Drain(cea_u32 timeout_ms) { CEA_UNUSED(timeout_ms); }
void WavePlayer::Stop() {}
void WavePlayer::Close() {}

} /* namespace cea */

#endif /* _WIN32_WCE */
