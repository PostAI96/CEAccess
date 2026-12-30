# CEAccess

**CEAccess** is an open-source, clean-room screen reader for **Windows CE** and
**Windows Mobile** (4.2 through 6.5 and Windows Embedded Compact 7), designed to
restore independent access to legacy handhelds, Pocket PCs, Smartphones, PDAs,
and industrial CE devices.

This MVP provides:

- **Input interception & routing**: Safe zero-hook `RegisterHotKey` fallback
  plus optional touch-panel and keyboard proxy drivers (`ceaccess_touch.dll`,
  `ceaccess_keybd.dll`) with sticky modifiers, short/long hardware-key timing,
  and 4-corner touch gestures.
- **Boot-loop watchdog**: Safe-boot crash-loop recovery (`BootWatchdog`) that
  automatically disables low-level driver hooks after repeated failed boots.
- **3-tier UI inspection**:
  1. Direct Win32/CommCtrl control probing (`UiInspector` + `CeaWin32Probe`).
  2. Persistent Off-Screen Model (`OsmModel` + `ReviewCursor`) fed by an
     optional GDI/WMGR stream driver (`CEA0:`).
  3. On-demand scoped GDI redraw capture for owner-drawn controls.
- **Out-of-process pluggable TTS**: Standalone `ceaccess_tts.exe` server using
  a documented `WM_COPYDATA` + `WM_APP` protocol with adapters for **eSpeak NG /
  Flite**, **SAPI / WinCE TTS**, and a deterministic **Mock** backend.
- **Portable C++98 codebase**: Zero `aygshell.dll` hard imports; compiles on
  MSVC (Visual Studio 2005/2008 + WM/WinCE SDKs), `arm-mingw32ce-g++` (`cegcc`),
  and host `clang++`/`g++` (`-std=c++98 -Wall -Wextra -Werror`).

## Repository Layout

```
include/cea/      Public C++98 headers
src/core/         Portable core logic (string, IPC ring buffer, watchdog,
                  speech, input router, OSM, text navigator, UI inspector)
src/pal/          Platform Abstraction Layer (host + WinCE)
src/hooks/        WinCE PSL patcher, CEA0: stream driver, touch/keybd proxies,
                  safe polling monitor, concrete Win32/GDI UI probes
src/tts/          Out-of-process TTS server, waveOut player, pluggable backends
src/app/          ceaccess.exe daemon and ceaccess_ctl.exe CLI utility
config/           Sample INI keymaps, settings, and user dictionary
build/            MSVC NMAKE build file (Makefile.msvc)
cmake/            CMake toolchain file for mingw32ce
tests/            Host unit test suite covering all core subsystems
docs/             Architecture and clean-room design notes
```

## Platform Installation Worktrees

Platform-specific CAB manifests, registry files, and deployment guides live on
dedicated branches checked out under `../ceaccess-targets/`:

- `target/wm5-wm6` (`../ceaccess-targets/wm5-wm6`) — Windows Mobile 5.0/6.0/6.1/6.5 (ARMv4I)
- `target/wm2003` (`../ceaccess-targets/wm2003`) — Pocket PC / Windows Mobile 2003 (WinCE 4.2, ARMv4)
- `target/wince-generic` (`../ceaccess-targets/wince-generic`) — Generic WinCE 4.2/5.0 handhelds & netbooks
- `target/wince6-7` (`../ceaccess-targets/wince6-7`) — Windows CE 6.0 / Windows Embedded Compact 7

## Building & Testing

Host unit tests (no WinCE toolchain required):

```sh
make test
```

Cross-compile for Windows CE / Windows Mobile with `cegcc`:

```sh
make wince CROSS=arm-mingw32ce-
```

Compile with Visual Studio 2005/2008 + Windows Mobile / WinCE SDK:

```cmd
nmake /f build\Makefile.msvc PLATFORM=WM5
```

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for full design details.

## License

MIT License — see [LICENSE](LICENSE).
