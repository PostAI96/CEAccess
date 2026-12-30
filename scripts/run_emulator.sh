#!/usr/bin/env bash
set -euo pipefail

# Launches Microsoft Device Emulator 3.0 under Wine with a Windows Mobile / CE
# ROM from /Users/stephen/MS/winceroms and mounts the matching CEAccess release
# bundle as the emulated Storage Card (triggering 2577\autorun.exe).
#
# Usage:
#   ./scripts/run_emulator.sh [wm65|ppc2003|sp2003] [extra DeviceEmulator args...]
#
# Note: wince40.bin is x86 CEPC and is not supported by the ARM build of
# DeviceEmulator.exe or current ARM CEAccess binaries.

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
ROMS_DIR="${ROMS_DIR:-$REPO_DIR/../winceroms}"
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

WINE_BIN="${WINE_BIN:-}"
if [ -z "$WINE_BIN" ]; then
    if command -v wine >/dev/null 2>&1; then
        WINE_BIN="$(command -v wine)"
    elif [ -x "$HOME/opt/wine/Wine Devel.app/Contents/Resources/wine/bin/wine" ]; then
        WINE_BIN="$HOME/opt/wine/Wine Devel.app/Contents/Resources/wine/bin/wine"
    elif [ -x "$HOME/opt/wine/bin/wine" ]; then
        WINE_BIN="$HOME/opt/wine/bin/wine"
    else
        WINE_FOUND="$(find "$HOME/opt/wine" -maxdepth 6 -type f -name wine 2>/dev/null | head -n 1 || true)"
        if [ -n "$WINE_FOUND" ]; then
            WINE_BIN="$WINE_FOUND"
        fi
    fi
fi

if [ -z "$WINE_BIN" ] || [ ! -x "$WINE_BIN" ]; then
    echo "Error: wine binary not found in PATH or \$HOME/opt/wine." >&2
    exit 1
fi

export WINEPREFIX="${WINEPREFIX:-$HOME/.wine-ce}"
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
