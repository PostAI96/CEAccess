#!/usr/bin/env bash
set -euo pipefail

# Launches Microsoft Device Emulator 3.0 under Wine (Linux x86_64, WINEARCH=win32)
# with a Windows Mobile / CE ROM from ../winceroms and mounts the matching
# CEAccess release bundle as the emulated Storage Card (triggering
# 2577\autorun.exe).
#
# Usage:
#   ./scripts/run_emulator.sh [wm65|ppc2003|sp2003] [extra DeviceEmulator args...]
#
# Note: On macOS Apple Silicon, DeviceEmulator.exe's 32-bit ARM JIT / SEH
# exception handling is incompatible with Wine + Rosetta 2 (both Wine 11 WoW64
# and GPTK wine32on64). Use scripts/run_emulator.bat or
# emulator-win/run_wm65.bat inside a Windows / Windows 11 ARM VM instead.
# wince40.bin is x86 CEPC and is not supported by DeviceEmulator.exe.

if [ "$(uname -s)" = "Darwin" ] && [ "$(uname -m)" = "arm64" ]; then
    echo "Error: DeviceEmulator.exe does not run reliably under macOS Apple Silicon Wine + Rosetta 2." >&2
    echo "Use scripts/run_emulator.bat (or ../emulator-win/run_wm65.bat) inside a Windows / Windows 11 ARM VM." >&2
    exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
ROMS_DIR="$(cd "${ROMS_DIR:-$REPO_DIR/../winceroms}" && pwd)"
DIST_DIR="${DIST_DIR:-$REPO_DIR/dist}"

PROFILE="${1:-wm65}"
if [ "$#" -gt 0 ]; then
    shift
fi

case "$PROFILE" in
    wm65)
        ROM_FILE="$ROMS_DIR/winmobil65.bin"
        MEM_SIZE="128"
        VIDEO_MODE="240x320x16"
        SHARED_DIR="$DIST_DIR/CEAccess-wm5-wm6"
        ;;
    ppc2003)
        ROM_FILE="$ROMS_DIR/pocketpc2003.bin"
        MEM_SIZE="64"
        VIDEO_MODE="240x320x16"
        SHARED_DIR="$DIST_DIR/CEAccess-wm2003"
        ;;
    sp2003)
        ROM_FILE="$ROMS_DIR/smartphone2003.bin"
        MEM_SIZE="64"
        VIDEO_MODE="176x220x16"
        SHARED_DIR="$DIST_DIR/CEAccess-wm2003"
        ;;
    *)
        echo "Usage: $0 [wm65|ppc2003|sp2003] [extra DeviceEmulator args...]" >&2
        exit 1
        ;;
esac

if [ ! -f "$ROM_FILE" ]; then
    echo "Error: ROM file not found: $ROM_FILE" >&2
    exit 1
fi

if [ ! -d "$SHARED_DIR" ]; then
    echo "Error: CEAccess bundle not found: $SHARED_DIR" >&2
    echo "Run ./scripts/package_release.sh first." >&2
    exit 1
fi

WINE_BIN="${WINE_BIN:-$(command -v wine || true)}"
if [ -z "$WINE_BIN" ] || [ ! -x "$WINE_BIN" ]; then
    echo "Error: wine binary not found in PATH (expected Linux x86_64 Wine with WINEARCH=win32)." >&2
    exit 1
fi

export WINEPREFIX="${WINEPREFIX:-$HOME/.wine-ce}"
export WINEARCH="${WINEARCH:-win32}"
export WINEDLLOVERRIDES="${WINEDLLOVERRIDES:-mscoree=}"

EMU_EXE="$WINEPREFIX/drive_c/Program Files/Microsoft Device Emulator/1.0/DeviceEmulator.exe"
if [ ! -f "$EMU_EXE" ]; then
    echo "Error: DeviceEmulator.exe not found at $EMU_EXE" >&2
    exit 1
fi

to_wine_path() {
    local p="$1"
    printf 'Z:%s' "$(printf '%s' "$p" | tr '/' '\\')"
}

ROM_WIN="$(to_wine_path "$ROM_FILE")"
SHARED_WIN="$(to_wine_path "$SHARED_DIR")"

echo "Launching Device Emulator 3.0 ($PROFILE):"
echo "  ROM:          $ROM_FILE"
echo "  Memory/Video: ${MEM_SIZE} MB, $VIDEO_MODE"
echo "  Storage Card: $SHARED_DIR"

exec "$WINE_BIN" "$EMU_EXE" \
    "$ROM_WIN" \
    /memsize "$MEM_SIZE" \
    /video "$VIDEO_MODE" \
    /sharedfolder "$SHARED_WIN" \
    /funckey 193 \
    "$@"
