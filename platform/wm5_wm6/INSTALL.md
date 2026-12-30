# Installing CEAccess on Windows Mobile 5.0 / 6.0 / 6.1 / 6.5

Targets ARMv4I devices running Windows Mobile 5.0, 6.0, 6.1, or 6.5 (Pocket PC
and Smartphone editions, WinCE 5.1 / 5.2 kernel).

## Build

```cmd
nmake /f build\Makefile.msvc PLATFORM=WM5
cabwiz.exe platform\wm5_wm6\ceaccess_wm5.inf /cpu ARMV4I
```

Or cross-compile with `cegcc`:

```sh
make wince CROSS=arm-mingw32ce-
```

## Security & Code Signing

- On carrier-locked WM5/WM6 devices, `ceaccess_hook.dll`, `ceaccess_touch.dll`,
  and `ceaccess_keybd.dll` require a **Privileged** signature (or an
  app-unlocked device) to load inside `gwes.exe` / `device.exe`.
- `ceaccess.exe` and `ceaccess_tts.exe` run in user mode. In **Safe Mode**
  (zero proxy drivers), no Privileged driver signing is needed.

## Recovery

If a proxy driver fails to confirm boot twice consecutively, `BootWatchdog`
automatically latches `HKLM\Software\CEAccess\Watchdog\SafeLock = 1` and passes
all input straight through to the OEM drivers. Reset with:

```
ceaccess_ctl.exe --watchdog-reset
```
