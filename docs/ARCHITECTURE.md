# CEAccess Architecture

CEAccess is built as a strictly clean-room, modular, C++98 assistive technology
framework for Windows CE 4.2–7.0 and Windows Mobile 2003–6.5.

## Design Goals

1. **Zero hard dependency on `aygshell.dll`**: Standard Windows CE devices
   (HPC, PDA, industrial terminals, netbooks) often omit `aygshell.dll`. The
   PAL probes `aygshell.dll` dynamically via `LoadLibrary`.
2. **Crash-isolated output**: Text-to-speech runs out-of-process in
   `ceaccess_tts.exe`, protecting the 32 MB per-process virtual address slot
   limit of WinCE 4.2/5.x and preventing synthesizer crashes from disrupting
   the shell or input drivers.
3. **Graceful degradation (Safe Mode first)**: Every platform supports the
   zero-hook `PollingMonitor` mode using `GetForegroundWindow`, child focus
   polling, and `RegisterHotKey`. Low-level drivers (`CEA0:`, touch proxy,
   keyboard proxy) are strictly optional and gated by `BootWatchdog`.
4. **Portable C++98 & 16-bit UTF-16**: All core logic uses `cea_wch` (16-bit
   unsigned on host, `wchar_t` on Win32/WinCE) and avoids C++11 features so it
   builds identically on MSVC 2005/2008, `mingw32ce`, and modern host compilers.

## Subsystem Layers

```
+-------------------------------------------------------------------+
|  User Interfaces / Entrypoints                                    |
|    ceaccess.exe (daemon)        ceaccess_ctl.exe (CLI control)    |
+---------------+-----------------------------------+---------------+
                |                                   |
                v                                   v
+-----------------------------------+   +---------------------------+
|  Portable Core (src/core/)        |   |  TTS Server (src/tts/)    |
|  - UiInspector (3-tier)           |   |  - ceaccess_tts.exe       |
|  - OsmModel & ReviewCursor        |   |  - WM_COPYDATA / WM_APP   |
|  - TextNavigator                  |   |  - CeaTtsBackend plugins: |
|  - InputRouter & TouchZoneRecog.  |   |      eSpeak NG / Flite    |
|  - SpeechQueue & TextNormalizer   |   |      SAPI / WinCE TTS     |
|  - BootWatchdog                   |   |      Mock (testing)       |
|  - CeaRingBuffer (SPSC lock-free) |   |  - waveOut PCM player     |
+---------------+-------------------+   +---------------------------+
                |
                v
+-------------------------------------------------------------------+
|  Platform Abstraction & WinCE Hooks (src/pal/, src/hooks/)        |
|  - Safe PollingMonitor (all CE 4.2 - 7.0, zero drivers)           |
|  - Win32 + Scoped GDI UI probes                                   |
|  - Optional CEA0: stream driver (Paint Recorder -> shared ring)   |
|  - Optional touch/keyboard proxy drivers (BootWatchdog gated)     |
|  - WinCE 4.2/5.x PSL dispatch table patcher (runtime guarded)     |
+-------------------------------------------------------------------+
```

## IPC Ring Buffer (`cea_ipc.h`)

The shared-memory ring buffer (`CEAccessOsmRing`) is single-producer
(driver/monitor), single-consumer (`ceaccess.exe`). Each frame consists of:

- `CeaOsmEventHeader` (type, payload length, hwnd/hdc, coordinates, sequence)
- Optional UTF-16 payload bytes (4-byte aligned)

If a record does not fit before the end of the circular buffer, a wrap marker
record (`CEA_OSM_EVT_WRAP`) is written so the reader jumps cleanly back to
offset 0.

## Out-of-Process TTS Protocol (`cea_tts_proto.h`)

`ceaccess_tts.exe` enforces single-instance execution via a named mutex
(`CEAccessTtsServerMutex`) and creates a hidden message window of class
`CEAccessTtsServerWnd`.

- `WM_COPYDATA` with `dwData == CEA_TTS_COPYDATA_SPEAK` sends a
  `CeaTtsSpeakPacket` containing flags (`INTERRUPT`, `SPELL`, `PHONETIC`,
  `SYNTH_TO_WAV`), an `index_mark_id`, and UTF-16 text.
- `CEA_TTS_MSG_*` (`WM_APP + 1 .. WM_APP + 10`) control stop, pause, resume,
  rate, volume, pitch, voice selection, status query, callback HWND
  registration, and shutdown.
- Completion/index marks are posted back to the callback HWND via
  `CEA_TTS_EVT_INDEX_MARK` (`WM_APP + 20`).

## Boot-Loop Watchdog (`cea_watchdog.h`)

Replacing `TOUCH`, `KEYBD`, or `Display` drivers inside `gwes.exe` carries
boot-loop risk if a driver faults before the shell loads. `BootWatchdog`
persists three counters in `HKLM\Software\CEAccess\Watchdog`:

- `FailedBoots`: incremented before enabling hooks at driver init.
- `SafeLock`: latched to `1` once `FailedBoots >= max_failed_boots` (default 2).
- `BootConfirmed`: cleared on boot attempt, set to `1` by `ceaccess.exe` once
  the shell finishes initializing.

If `SafeLock` is set, proxy drivers pass all input straight through to the OEM
driver without activating CEAccess hooks until the user explicitly resets the
lock via `ceaccess_ctl.exe --watchdog-reset`.

## Three-Tier UI Inspection (`cea_ui.h`)

1. **Tier 1 (Direct Win32/CommCtrl)**: Queries control text, selection, caret,
   state flags, and item counts via standard window messages.
2. **Tier 2 (Persistent OSM)**: Falls back to `OsmModel::QueryLinesInRect` when
   Tier 1 yields no meaningful label/text for a control bounding rect.
3. **Tier 3 (Scoped GDI Capture)**: For owner-drawn controls, issues
   `CEA_IOCTL_BEGIN_GDI_CAPTURE`, forces synchronous repaint via
   `RedrawWindow(..., RDW_INVALIDATE | RDW_UPDATENOW)`, ends capture, and
   extracts text drawn during the repaint.
