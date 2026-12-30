#!/usr/bin/env bash
set -euo pipefail

# Stages ready-to-deploy CEAccess bundles for all 4 target platforms in dist/.

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
TARGETS_DIR="${TARGETS_DIR:-$REPO_DIR/../ceaccess-targets}"
BIN_DIR="$REPO_DIR/build-wince"
CFG_DIR="$REPO_DIR/config"
ESPEAK_DATA="${ESPEAK_DATA:-/opt/homebrew/share/espeak-ng-data}"
DIST="$REPO_DIR/dist"

if [ ! -f "$BIN_DIR/ceaccess.exe" ] || [ ! -f "$BIN_DIR/espeak-ng.dll" ] || [ ! -f "$BIN_DIR/autorun.exe" ]; then
    echo "Error: build-wince binaries missing. Run 'make wince' and 'scripts/build_espeak_wince.sh' first." >&2
    exit 1
fi

rm -rf "$DIST"
mkdir -p \
    "$DIST/CEAccess-wince-generic-portable/config" \
    "$DIST/CEAccess-wm5-wm6/config" \
    "$DIST/CEAccess-wm2003/config" \
    "$DIST/CEAccess-wince6-7/config"

copy_common_app() {
    local dst="$1"
    cp "$BIN_DIR/ceaccess.exe" "$BIN_DIR/ceaccess_tts.exe" "$BIN_DIR/ceaccess_ctl.exe" "$BIN_DIR/espeak-ng.dll" "$dst/"
    mkdir -p "$dst/2577"
    cp "$BIN_DIR/autorun.exe" "$dst/2577/autorun.exe"
    cp "$CFG_DIR/ceaccess.ini" "$CFG_DIR/keymap_default.ini" "$CFG_DIR/userdic_en.txt" "$dst/config/"
    if [ -d "$ESPEAK_DATA" ]; then
        cp -RL "$ESPEAK_DATA" "$dst/espeak-ng-data"
    fi
}

# 1. Generic Windows CE 4.2/5.0 portable SD card bundle (zero drivers, zero aygshell)
copy_common_app "$DIST/CEAccess-wince-generic-portable"
cp "$BIN_DIR/autorun.exe" "$DIST/CEAccess-wince-generic-portable/AutoRun.exe"
if [ -d "$TARGETS_DIR/wince-generic/platform/wince_generic" ]; then
    cp "$TARGETS_DIR/wince-generic/platform/wince_generic/"* "$DIST/CEAccess-wince-generic-portable/"
    cp "$TARGETS_DIR/wince-generic/platform/wince_generic/keymap_handheld.ini" "$DIST/CEAccess-wince-generic-portable/config/keymap_default.ini"
fi

# 2. Windows Mobile 5.0-6.5 bundle (includes optional proxy/hook drivers)
copy_common_app "$DIST/CEAccess-wm5-wm6"
cp "$BIN_DIR/ceaccess_hook.dll" "$BIN_DIR/ceaccess_touch.dll" "$BIN_DIR/ceaccess_keybd.dll" "$DIST/CEAccess-wm5-wm6/"
if [ -d "$TARGETS_DIR/wm5-wm6/platform/wm5_wm6" ]; then
    cp "$TARGETS_DIR/wm5-wm6/platform/wm5_wm6/"* "$DIST/CEAccess-wm5-wm6/"
    cp "$TARGETS_DIR/wm5-wm6/platform/wm5_wm6/keymap_wm5.ini" "$DIST/CEAccess-wm5-wm6/config/keymap_default.ini"
fi

# 3. Pocket PC / Windows Mobile 2003 bundle (includes optional proxy/hook drivers)
copy_common_app "$DIST/CEAccess-wm2003"
cp "$BIN_DIR/ceaccess_hook.dll" "$BIN_DIR/ceaccess_touch.dll" "$BIN_DIR/ceaccess_keybd.dll" "$DIST/CEAccess-wm2003/"
if [ -d "$TARGETS_DIR/wm2003/platform/wm2003" ]; then
    cp "$TARGETS_DIR/wm2003/platform/wm2003/"* "$DIST/CEAccess-wm2003/"
fi

# 4. Windows CE 6.0 / WEC 7 safe user-mode bundle
copy_common_app "$DIST/CEAccess-wince6-7"
if [ -d "$TARGETS_DIR/wince6-7/platform/wince6_7" ]; then
    cp "$TARGETS_DIR/wince6-7/platform/wince6_7/"* "$DIST/CEAccess-wince6-7/"
fi

echo "Staged release bundles in $DIST:"
ls -1 "$DIST"
