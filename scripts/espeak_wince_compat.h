#ifndef CEA_ESPEAK_WINCE_COMPAT_H
#define CEA_ESPEAK_WINCE_COMPAT_H

/*
 * Minimal Windows CE compatibility header force-included when cross-compiling
 * libespeak-ng 1.52.0 with arm-mingw32ce.
 */

#ifdef _WIN32_WCE

#ifndef HAVE_CONFIG_H
#define HAVE_CONFIG_H 1
#endif

/* Avoid desktop-only audio/async/mbrola paths */
#ifndef PLATFORM_WINDOWS
#define PLATFORM_WINDOWS 1
#endif

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Provide POSIX errno value fallbacks only if missing from mingwrt */
#include <errno.h>
#ifndef ENOENT
#define ENOENT 2
#endif
#ifndef EIO
#define EIO 5
#endif
#ifndef ENOMEM
#define ENOMEM 12
#endif
#ifndef EACCES
#define EACCES 13
#endif
#ifndef EINVAL
#define EINVAL 22
#endif
#ifndef ERANGE
#define ERANGE 34
#endif

int cea_espeak_stat_stub(const char* path, void* st);
char* cea_espeak_getenv_stub(const char* name);
char* cea_espeak_setlocale_stub(int category, const char* locale);
char* cea_espeak_strerror_stub(int errnum);
int cea_espeak_strerror_r_stub(int errnum, char* buf, size_t buflen);

#ifdef __cplusplus
}
#endif

#endif /* _WIN32_WCE */

#endif /* CEA_ESPEAK_WINCE_COMPAT_H */
