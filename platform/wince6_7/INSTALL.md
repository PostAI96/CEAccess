# Installing CEAccess on Windows CE 6.0 / Windows Embedded Compact 7

Windows CE 6.0 and WEC 7 redesigned the kernel memory architecture:

- `SetKMode` and `SetProcPermissions` were removed.
- User-mode processes can no longer directly patch `UserKInfo[KINX_APISETS]`.
- Drivers loaded into kernel space (`nk.exe`) must be built for kernel mode.

## Recommended Deployment (All CE 6.0 / WEC 7 Devices)

Use `platform/wince6_7/ceaccess_ce6.inf` (Safe User-Mode). `cea_psl_is_supported()`
automatically returns `false` on `dwMajorVersion >= 6`, and `ceaccess.exe` runs
cleanly using `PollingMonitor`, `RegisterHotKey`, direct Win32/CommCtrl
inspection, and out-of-process `ceaccess_tts.exe`.

## Optional Kernel-Mode Driver (OEM / Platform Builder Images)

For custom CE 6.0 / WEC 7 OS images where you control `nk.exe` / `ce.bib`,
`k_ceaccess_hook.def` and `drivers_ce6.reg` provide the starting point for
hosting `CEA0:` in kernel space (note: `DEVFLAGS_LOADLIBRARY` / `udevice.exe`
user-mode hosting cannot patch kernel API tables).
