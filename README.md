# CEAccess

**CEAccess** is an open-source, clean-room screen reader for **Windows CE** and
**Windows Mobile** (CE 4.2–7.0 / WM 2003–6.5), restoring independent access for
blind and low-vision users to legacy Pocket PCs, Smartphones, Handheld PCs,
netbooks, PDAs, and industrial CE devices.

Commercial Windows Mobile screen readers are no longer available, and generic
Windows CE handhelds historically had no screen-reader support at all. CEAccess
exists to fill that gap with a clean-room, MIT-licensed, portable C++98 codebase
that anyone can build, audit, extend, and deploy.

---

## Project Goals

1. **Universal Windows CE & Mobile Coverage** — Target Pocket PC / WM 2003
   (WinCE 4.2, ARMv4), Windows Mobile 5.0–6.5 (WinCE 5.1/5.2, ARMv4I), generic
   non-WM Windows CE 4.2/5.0 handhelds and netbooks, and Windows CE 6.0 /
   Windows Embedded Compact 7. Zero hard imports of `aygshell.dll` (`aygshell.dll`
   is probed dynamically via `LoadLibrary`).
2. **Safe-Mode First & Boot-Loop Protection** — Provide a zero-hook
   `PollingMonitor` + `RegisterHotKey` mode that runs safely out of the box on
   every device. Optional low-level proxy drivers (`ceaccess_hook.dll`,
   `ceaccess_touch.dll`, `ceaccess_keybd.dll`) are strictly gated by
   `BootWatchdog`, which latches `SafeLock` after repeated unconfirmed boots.
3. **Crash-Isolated Output Architecture** — Run Text-to-Speech (and planned
   Braille output) out-of-process (`ceaccess_tts.exe`) to respect the 32 MB
   per-process virtual address slot limit on WinCE 4.2/5.x and prevent engine
   faults from destabilizing `gwes.exe` or input handling.
4. **Pluggable, Open-Source Speech** — Documented `WM_COPYDATA` / `WM_APP` TTS
   server protocol with adapters for **eSpeak NG / Flite**, **SAPI / WinCE TTS**,
   and a deterministic **Mock** backend for testing and bring-up.
5. **Portable C++98 Toolchain Support** — Strict C++98 with portable 16-bit
   UTF-16 (`cea_wch`), building cleanly on **Visual Studio 2005/2008 + WM/WinCE
   SDKs**, **`arm-mingw32ce-g++` (`cegcc` GCC 9.3.0)**, and host
   `clang++`/`g++` (`-std=c++98 -Wall -Wextra -Werror`).
6. **Clean-Room & Extensible** — 100% original design, protocols, identifiers,
   configs, and docs under the MIT license, ready for community keymaps, user
   dictionaries, and future scripting support.

---

## Milestones & Roadmap

### Milestone 0 — Architecture, Clean-Room Core & Build Infrastructure *(Completed)*
- [x] Documented clean-room architecture and IPC/TTS protocols ([docs/ARCHITECTURE.md](docs/ARCHITECTURE.md))
- [x] Portable C++98 headers (`include/cea/*.h`) and UTF-16 `WString` utilities
- [x] Lock-free SPSC shared-memory ring buffer (`CeaRingBuffer`)
- [x] `BootWatchdog` safe-boot crash-loop recovery
- [x] `TextNormalizer`, `CeaUserDict`, punctuation expansion, phonetic spelling, and `SpeechQueue`
- [x] `InputRouter` with INI keymaps, sticky modifiers, `HardwareKeyTracker`, and 4-corner `TouchZoneRecognizer`
- [x] Persistent `OsmModel` (memory-DC `BitBlt` transfer, rect eviction, line grouping) and `ReviewCursor`
- [x] `TextNavigator` (char, word, sentence, line, paragraph)
- [x] 3-tier `UiInspector` (Win32/CommCtrl → Persistent OSM → Scoped GDI redraw capture)
- [x] Host unit test suite (**293 passed, 0 failed**) under `-std=c++98 -Wall -Wextra -Werror`
- [x] Four platform installation branches/worktrees (`target/wm5-wm6`, `target/wm2003`, `target/wince-generic`, `target/wince6-7`)

### Milestone 1 — Cross-Compilation & On-Device Bring-Up *(In Progress)*
- [x] Native `arm-mingw32ce` toolchain setup on macOS Apple Silicon (GCC 9.3.0)
- [x] Verified zero-warning cross-compilation of all 7 ARM WinCE binaries (`ceaccess.exe`, `ceaccess_tts.exe`, `ceaccess_ctl.exe`, `espeak-ng.dll`, `ceaccess_hook.dll`, `ceaccess_touch.dll`, `ceaccess_keybd.dll`) — PE32 ARM, Subsystem 9, `COREDLL.dll` only
- [ ] On-device / emulator smoke test in Safe Mode (`PollingMonitor` + `ceaccess_ctl.exe --speak`)

### Milestone 2 — Live Speech Synthesis & Interactive Core
- [x] Cross-compile standalone `espeak-ng.dll` (1.52.0, Klatt, 141 voices) for ARM Windows CE (`scripts/build_espeak_wince.sh`)
- [x] Wire live PCM synthesis in `EspeakTtsBackend` into double/quad-buffered `WavePlayer` (`waveOut`) + host `make test-espeak` verification (27,935 samples @ 22050 Hz)
- [x] Integrate `CEAccessOsmRing` draining, `PollingMonitor`, `UiInspector`, `TouchZoneRecognizer`, `CeaConfig`, and `RegisterHotKey` dispatch into `ceaccess.exe`
- [ ] Complete SAPI / WinCE TTS engine adapter
- [ ] On-device tuning for focus change announcements and keyboard echo

### Milestone 3 — Richer App Access, Scripting & Accessible Input
- [x] WinCE 4.2/5.x `ExtTextOutW`, `DrawTextW`, `BitBlt`, `StretchBlt`, `FillRect`, `CreateCompatibleDC`, `DeleteDC`, `GetDC`, `ReleaseDC`, `BeginPaint`, `EndPaint`, and `SetCaretPos` paint recording + 256-slot HDC table in `ceaccess_hook.dll`
- [x] `TouchPanel` and `KeybdDriver` proxy ring-event forwarding (`ceaccess_touch.dll`, `ceaccess_keybd.dll`)
- [ ] Control-specific navigation for ListView, TreeView, ComboBox, Edit, Tab, Menu, and Soft Keys
- [ ] Accessible virtual keyboard / SIP and hardware-key remapping profiles
- [ ] Lightweight app-specific scripting layer (e.g., Lua 5.x)

### Milestone 4 — Braille, Packaging & Community Releases
- [ ] Out-of-process Braille engine using LibLouis translation tables
- [ ] Serial and Bluetooth Braille display transport plugins (Microsoft BT & Widcomm stacks)
- [ ] Signed CAB installers for WM 2003 and WM 5.0–6.5, plus portable `\Storage Card` bundles for generic WinCE
- [ ] Optional WinCE 6.0 / WEC 7 OEM Platform Builder driver package

---

## Building & Testing

### Host Unit Tests (No WinCE Toolchain Required)

```sh
make syntax-check
make test
```

### Cross-Compile for Windows CE / Windows Mobile (`arm-mingw32ce`)

On macOS Apple Silicon (after installing `arm-mingw32ce` to `~/opt/mingw32ce`):

```sh
export PATH="$HOME/opt/mingw32ce/bin:$PATH"
make wince CROSS=arm-mingw32ce-
```

Produces ARM PE Windows CE binaries under `build-wince/`:
- `ceaccess.exe` — main daemon (Safe Mode + optional `CEA0:` client)
- `ceaccess_tts.exe` — standalone out-of-process TTS server
- `ceaccess_ctl.exe` — CLI utility (`--speak`, `--stop`, `--status`, `--watchdog-reset`, `--safe-mode`)
- `autorun.exe` — Storage Card AutoRun launcher (deployed as `2577\autorun.exe` and `AutoRun.exe`)
- `ceaccess_hook.dll` — optional `CEA0:` stream driver & paint recorder
- `ceaccess_touch.dll` — optional touch-panel proxy driver
- `ceaccess_keybd.dll` — optional keyboard proxy driver

### Visual Studio 2005 / 2008 + Windows Mobile / WinCE SDKs

```cmd
nmake /f build\Makefile.msvc PLATFORM=WM5
nmake /f build\Makefile.msvc PLATFORM=WM2003
nmake /f build\Makefile.msvc PLATFORM=WINCE5
nmake /f build\Makefile.msvc PLATFORM=WINCE6
```

### CMake

```sh
cmake -B build-cmake -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw32ce.cmake
cmake --build build-cmake
```

---

## Storage Card AutoRun (`2577\autorun.exe`)

CEAccess includes a lightweight, `COREDLL.dll`-only Storage Card AutoRun
launcher (`src/app/ceaccess_autorun.cpp`), staged by `scripts/package_release.sh`:

- **Windows Mobile (WM 2003 / 5.0 / 6.x):** When a Storage Card or emulator
  shared folder is mounted, the OS automatically runs
  `\Storage Card\2577\autorun.exe install`. It checks whether `CEAccessMainWnd`
  is already running, strips the trailing `2577\` directory, locates
  `<card>\ceaccess.exe` (or `<card>\CEAccess\ceaccess.exe`), and launches it.
- **On card removal:** The OS invokes `\Storage Card\2577\autorun.exe uninstall`,
  which posts `WM_CLOSE` to `CEAccessMainWnd` and `CEA_TTS_MSG_SHUTDOWN` to
  `CEAccessTtsServerWnd`.
- **Generic Windows CE:** `CEAccess-wince-generic-portable` also includes
  `AutoRun.exe` at the bundle root for shells that execute
  `\Storage Card\AutoRun.exe` with an empty command line.

---

## Testing in Microsoft Device Emulator 3.0

### Prerequisites — Downloading ROMs and Device Emulator 3.0

Windows CE / Windows Mobile ROM images and Microsoft's emulator binaries are
**not** included in this clean-room repository. Download them separately:

1. **ROM images (Internet Archive):**
   The test ROMs used for CEAccess come from the **Windows CE and Mobile ROMs
   Collection** on Archive.org:
   - https://archive.org/details/winceroms
   - Tested ARM images: `winmobil65.bin`, `pocketpc2003.bin`,
     `smartphone2003.bin` (`wince40.bin` is x86 CEPC and is not supported by
     `DeviceEmulator.exe`).
   - Place the `.bin` files in a sibling `../winceroms/` directory next to your
     `ceaccess` checkout (or override with the `ROMS_DIR` environment variable
     when using `scripts/run_emulator.sh`).

2. **Microsoft Device Emulator 3.0 (Wayback Machine archive):**
   - Standalone installer (`vs_emulator.exe`, SHA-1
     `a0de78a04e0af037027512f9c89c4a4d18896132`):
     https://web.archive.org/web/20091010101933id_/http://download.microsoft.com/download/8/7/c/87c1f761-6deb-4cf4-90e5-65363f7bb7da/vs_emulator.exe
   - Either install it normally on Windows (`scripts\run_emulator.bat` detects
     it automatically under `Program Files` / `Program Files (x86)`), or extract
     `sde_vsd.msi` into a sibling `../emulator-win/DeviceEmulator/` folder (or
     set `EMU_EXE` to override the path).

### Stage Release Bundles

Stage release bundles (includes `espeak-ng.dll`, `espeak-ng-data`, and
`2577/autorun.exe`):
```sh
./scripts/package_release.sh
```

### Windows / Windows 11 ARM VM (Recommended on Apple Silicon)

Microsoft Device Emulator 3.0's 32-bit ARM-to-x86 dynamic recompiler relies on
guarded memory pages and `STATUS_LONGJUMP` SEH unwinding that crashes under
macOS Apple Silicon **Wine + Rosetta 2** (both Wine 11 WoW64 and Game Porting
Toolkit `wine32on64`). Run `DeviceEmulator.exe` inside a Windows or Windows 11
ARM VM (e.g., VMware Fusion) instead:

1. Share the parent `MS` folder (containing `winceroms`, `ceaccess`, and
   `emulator-win`) with the Windows VM.
2. Run a turnkey launcher from `emulator-win\` or use `scripts\run_emulator.bat`:
   ```cmd
   emulator-win\run_wm65.bat                 :: winmobil65.bin (128 MB, 240x320x16)
   emulator-win\run_ppc2003.bat              :: pocketpc2003.bin (64 MB, 240x320x16)
   emulator-win\run_sp2003.bat               :: smartphone2003.bin (64 MB, 176x220x16)

   ceaccess\scripts\run_emulator.bat wm65    :: equivalent profile launcher
   ```

Each launcher uses `pushd` (so VMware UNC paths like
`\\vmware-host\Shared Folders\MS` map cleanly to a drive letter), mounts the
matching `dist\CEAccess-*` bundle as `\Storage Card` (triggering
`2577\autorun.exe`), and sets `/funckey 193` (Right Alt / Host key). Set
`EMU_EXE` if `DeviceEmulator.exe` is stored in a custom location.

### Linux x86_64 (Wine `WINEARCH=win32`)

```sh
./scripts/run_emulator.sh wm65      # winmobil65.bin (128 MB, 240x320x16)
./scripts/run_emulator.sh ppc2003   # pocketpc2003.bin (64 MB, 240x320x16)
./scripts/run_emulator.sh sp2003    # smartphone2003.bin (64 MB, 176x220x16)
```

The shell script uses `WINEPREFIX="$HOME/.wine-ce"`, `WINEARCH=win32`,
`WINEDLLOVERRIDES="mscoree="`, and `/funckey 193`, and exits with an explanation
if invoked on macOS Apple Silicon.

> **Note:** `pocketpc2003.bin` and `smartphone2003.bin` target strict ARMv4 CPUs;
> if the default ARMv4T build hits an illegal instruction on 2003 ROMs, rebuild
> with `-march=armv4 -marm`. `wince40.bin` is x86 CEPC and requires an x86 CE
> build rather than `DeviceEmulator.exe`.

---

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
scripts/          eSpeak NG WinCE cross-build, release packager, and emulator launchers
tests/            Host unit test suite covering all core subsystems
docs/             Architecture and clean-room design notes
```

## Platform Installation Branches

Each Windows CE / Windows Mobile target has its own installation files and
documentation on a dedicated branch:

| Branch | Target OS | Contents |
|---|---|---|
| `target/wm5-wm6` | Windows Mobile 5.0 / 6.0 / 6.1 / 6.5 (ARMv4I) | `platform/wm5_wm6/` CAB INF, setup DLL, keymap, install guide |
| `target/wm2003` | Pocket PC / Windows Mobile 2003 (WinCE 4.2, ARMv4) | `platform/wm2003/` CAB INF, setup DLL, install guide |
| `target/wince-generic` | Generic WinCE 4.2 / 5.0 handhelds & netbooks | `platform/wince_generic/` `.reg`, handheld keymap, portable SD layout |
| `target/wince6-7` | Windows CE 6.0 / Windows Embedded Compact 7 | `platform/wince6_7/` safe user-mode CAB INF, `.reg`, kernel driver `.def` |

## Clean-Room Policy

CEAccess is developed from public Windows CE / Windows Mobile documentation and
clean-room functional specifications. No proprietary binaries, source code,
strings, GUIDs, configuration files, or assets from any commercial screen reader
are included in this repository.

## License

MIT License — see [LICENSE](LICENSE).
