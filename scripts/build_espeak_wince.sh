#!/usr/bin/env bash
set -euo pipefail

# Build standalone ARM Windows CE espeak-ng.dll (1.52.0) using arm-mingw32ce.
# Output: build-wince/espeak-ng.dll

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
ESPEAK_TAG="${ESPEAK_TAG:-1.52.0}"
SRC="${ESPEAK_SRC:-/tmp/espeak-ng-src}"
BUILD="/tmp/espeak-ng-wince-build"
OUT_DIR="$REPO_DIR/build-wince"
CROSS="${CROSS:-arm-mingw32ce-}"
CC="${CROSS}gcc"
OBJDUMP="${CROSS}objdump"

if ! command -v "$CC" >/dev/null 2>&1; then
    echo "Error: $CC not found in PATH" >&2
    exit 1
fi

if [ ! -d "$SRC/src/libespeak-ng" ]; then
    echo "Cloning espeak-ng $ESPEAK_TAG into $SRC ..."
    rm -rf "$SRC"
    git clone --depth=1 --branch "$ESPEAK_TAG" https://github.com/espeak-ng/espeak-ng.git "$SRC"
fi

rm -rf "$BUILD"
mkdir -p "$BUILD/include" "$OUT_DIR"

cat > "$BUILD/include/config.h" << 'CFG'
#define HAVE_MKSTEMP 0
#define USE_ASYNC 0
#define USE_KLATT 1
#define USE_LIBPCAUDIO 0
#define USE_LIBSONIC 0
#define USE_MBROLA 0
#define USE_SPEECHPLAYER 0
#define PACKAGE_VERSION "1.52.0"
CFG

cat > "$BUILD/include/errno.h" << 'ERRNOH'
#ifndef CEA_WINCE_ERRNO_H
#define CEA_WINCE_ERRNO_H
#include <stddef.h>
#define EPERM   1
#define ENOENT  2
#define ESRCH   3
#define EINTR   4
#define EIO     5
#define ENXIO   6
#define E2BIG   7
#define ENOEXEC 8
#define EBADF   9
#define ECHILD  10
#define EAGAIN  11
#define ENOMEM  12
#define EACCES  13
#define EFAULT  14
#define EBUSY   16
#define EEXIST  17
#define EXDEV   18
#define ENODEV  19
#define ENOTDIR 20
#define EISDIR  21
#define EINVAL  22
#define ENFILE  23
#define EMFILE  24
#define ENOTTY  25
#define EFBIG   27
#define ENOSPC  28
#define ESPIPE  29
#define EROFS   30
#define EPIPE   32
#define EDOM    33
#define ERANGE  34
#define ENAMETOOLONG 38
#define ENOSYS  40
extern int* __cdecl _errno(void);
#define errno (*_errno())
#endif
ERRNOH

cat > "$BUILD/include/locale.h" << 'LOCALEH'
#ifndef CEA_WINCE_LOCALE_H
#define CEA_WINCE_LOCALE_H
#define LC_ALL      0
#define LC_COLLATE  1
#define LC_CTYPE    2
#define LC_MONETARY 3
#define LC_NUMERIC  4
#define LC_TIME     5
char* setlocale(int category, const char* locale);
#endif
LOCALEH

cat > "$BUILD/espeak-ng.def" << 'DEF'
LIBRARY espeak-ng
EXPORTS
    espeak_Initialize
    espeak_SetSynthCallback
    espeak_Synth
    espeak_Cancel
    espeak_SetParameter
    espeak_GetParameter
    espeak_SetVoiceByName
    espeak_ListVoices
    espeak_Terminate
DEF

CFLAGS=(
    -O2
    -D_WIN32_WCE=0x0500
    -DUNICODE
    -D_UNICODE
    -DHAVE_CONFIG_H=1
    -DLIBESPEAK_NG_EXPORT=1
    -DPATH_ESPEAK_DATA=\"\\Windows\\CEAccess\\espeak-ng-data\"
    -fno-exceptions
    -fwrapv
    -w
    -I"$BUILD/include"
    -I"$SRC/src/include"
    -I"$SRC/src/include/compat"
    -I"$SRC/src/libespeak-ng"
    -I"$SRC/src/ucd-tools/src/include"
)

LIB_SRCS=(
    common.c
    mnemonics.c
    error.c
    ieee80.c
    compiledata.c
    compiledict.c
    dictionary.c
    encoding.c
    intonation.c
    klatt.c
    langopts.c
    numbers.c
    phoneme.c
    phonemelist.c
    readclause.c
    setlengths.c
    soundicon.c
    spect.c
    ssml.c
    synthdata.c
    synthesize.c
    tr_languages.c
    translate.c
    translateword.c
    voices.c
    wavegen.c
    speech.c
    espeak_api.c
)

UCD_SRCS=(
    case.c
    categories.c
    ctype.c
    proplist.c
    scripts.c
    tostring.c
)

OBJS=()

echo "Compiling libespeak-ng ($ESPEAK_TAG) for ARM Windows CE..."
for f in "${LIB_SRCS[@]}"; do
    obj="$BUILD/lib_${f%.c}.o"
    "$CC" "${CFLAGS[@]}" -c "$SRC/src/libespeak-ng/$f" -o "$obj"
    OBJS+=("$obj")
done

for f in "${UCD_SRCS[@]}"; do
    obj="$BUILD/ucd_${f%.c}.o"
    "$CC" "${CFLAGS[@]}" -c "$SRC/src/ucd-tools/src/$f" -o "$obj"
    OBJS+=("$obj")
done

echo "Compiling WinCE compatibility shims..."
"$CC" "${CFLAGS[@]}" -c "$SCRIPT_DIR/espeak_wince_compat.c" -o "$BUILD/espeak_wince_compat.o"
OBJS+=("$BUILD/espeak_wince_compat.o")

echo "Linking $OUT_DIR/espeak-ng.dll ..."
"$CC" -shared -o "$OUT_DIR/espeak-ng.dll" "${OBJS[@]}" "$BUILD/espeak-ng.def" -lm -lcoredll

echo "Verifying exports and imports..."
"$OBJDUMP" -f -p "$OUT_DIR/espeak-ng.dll" | grep -E "file format|architecture|Subsystem|DLL Name:|espeak_" | head -n 40
ls -lh "$OUT_DIR/espeak-ng.dll"

if [ "${KEEP_SRC:-0}" != "1" ]; then
    rm -rf "$BUILD"
fi
echo "DONE: $OUT_DIR/espeak-ng.dll"
