# Installing CEAccess on Pocket PC / Windows Mobile 2003 (WinCE 4.2)

Targets ARMv4 devices running Windows Mobile 2003 / 2003 SE (WinCE 4.2).
Key difference from WM5/WM6: WM2003 uses ARMv4 (no Thumb interworking assumed)
and lacks persistent registry-on-flash on many devices (hard reset or drained
backup battery clears `\Windows`).

## Build

```cmd
nmake /f build\Makefile.msvc PLATFORM=WM2003
cabwiz.exe platform\wm2003\ceaccess_wm2003.inf /cpu ARMV4
```

## Notes

- Copy `ceaccess.ini` and `keymap_default.ini` backups to `\Storage Card\CEAccess\`
  so settings survive battery depletion.
- `WinCE 4.2` exposes `UserKInfo[KINX_APISETS]` at `0xFFFFCB60` and allows
  `SetKMode(TRUE)` without WM5 privileged code signing enforcement.
- `BootWatchdog` still protects against boot loops during soft resets.
