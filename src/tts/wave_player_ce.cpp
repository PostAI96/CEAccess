#if defined(_WIN32_WCE)

/*
 * Low-latency WinCE waveOut 16-bit mono PCM player with instant reset on Stop.
 */

#include "cea/cea_types.h"
#include <windows.h>
#include <mmsystem.h>
#include <string.h>

namespace cea {

class WavePlayer {
public:
    WavePlayer()
        : hwave_(0),
          sample_rate_(0),
          buf_idx_(0) {
        memset(hdrs_, 0, sizeof(hdrs_));
        memset(bufs_, 0, sizeof(bufs_));
        InitializeCriticalSection(&cs_);
    }

    ~WavePlayer() {
        Close();
        DeleteCriticalSection(&cs_);
    }

    bool Open(cea_u32 sample_rate) {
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
        if (mm == MMSYSERR_NOERROR && hwave_ != 0) {
            sample_rate_ = sample_rate;
            LeaveCriticalSection(&cs_);
            return true;
        }
        hwave_ = 0;
        LeaveCriticalSection(&cs_);
        return false;
    }

    bool PlayPcm(const cea_i16* samples, size_t count, cea_u32 sample_rate) {
        if (samples == 0 || count == 0) {
            return false;
        }
        if (!Open(sample_rate)) {
            return false;
        }

        EnterCriticalSection(&cs_);
        int idx = buf_idx_;
        buf_idx_ = (buf_idx_ + 1) & 1;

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
        if (mm == MMSYSERR_NOERROR) {
            mm = waveOutWrite(hwave_, &hdrs_[idx], sizeof(WAVEHDR));
        }
        LeaveCriticalSection(&cs_);
        return mm == MMSYSERR_NOERROR;
    }

    void Stop() {
        EnterCriticalSection(&cs_);
        if (hwave_ != 0) {
            waveOutReset(hwave_);
        }
        LeaveCriticalSection(&cs_);
    }

    void Close() {
        EnterCriticalSection(&cs_);
        CloseLocked();
        LeaveCriticalSection(&cs_);
    }

private:
    void CloseLocked() {
        if (hwave_ != 0) {
            waveOutReset(hwave_);
            for (int i = 0; i < 2; ++i) {
                if (hdrs_[i].dwFlags & WHDR_PREPARED) {
                    waveOutUnprepareHeader(hwave_, &hdrs_[i], sizeof(WAVEHDR));
                }
                if (bufs_[i] != 0) {
                    delete[] bufs_[i];
                    bufs_[i] = 0;
                }
                memset(&hdrs_[i], 0, sizeof(WAVEHDR));
            }
            waveOutClose(hwave_);
            hwave_ = 0;
            sample_rate_ = 0;
        }
    }

    HWAVEOUT hwave_;
    cea_u32 sample_rate_;
    int buf_idx_;
    WAVEHDR hdrs_[2];
    cea_u8* bufs_[2];
    CRITICAL_SECTION cs_;
};

} /* namespace cea */

#endif /* _WIN32_WCE */
