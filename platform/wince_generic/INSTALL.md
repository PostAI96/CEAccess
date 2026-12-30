# Installing CEAccess on Generic Windows CE 4.2 / 5.0 Devices

Targets standard non-Windows-Mobile Windows CE devices: Handheld PCs, netbooks,
industrial PDAs, navigation units, and embedded shells that often omit
`aygshell.dll`.

## Why CEAccess Works Here

- Core binaries and PAL contain **zero hard imports of `aygshell.dll`** (probed
  dynamically via `LoadLibrary`).
- Portable execution directly from `\Storage Card\CEAccess\` — no CAB or
  `CEAppManager` required.
- Safe Mode (`PollingMonitor` + `RegisterHotKey`) runs immediately with zero
  registry driver changes.

## Deployment

See [deploy_storage_card.txt](deploy_storage_card.txt) and optionally import
[ceaccess_wince.reg](ceaccess_wince.reg).
