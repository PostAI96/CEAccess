#ifndef CEA_TYPES_H
#define CEA_TYPES_H

/*
 * CEAccess portable fixed-width types and platform macros (strict C++98 / C89).
 */

#include <stddef.h>

#if defined(_MSC_VER)
typedef unsigned __int8  cea_u8;
typedef unsigned __int16 cea_u16;
typedef unsigned __int32 cea_u32;
typedef unsigned __int64 cea_u64;
typedef __int8           cea_i8;
typedef __int16          cea_i16;
typedef __int32          cea_i32;
typedef __int64          cea_i64;
#else
#include <stdint.h>
typedef uint8_t  cea_u8;
typedef uint16_t cea_u16;
typedef uint32_t cea_u32;
typedef uint64_t cea_u64;
typedef int8_t   cea_i8;
typedef int16_t  cea_i16;
typedef int32_t  cea_i32;
typedef int64_t  cea_i64;
#endif

typedef int cea_bool;
#define CEA_TRUE  1
#define CEA_FALSE 0

/*
 * Windows CE / Win32 uses 16-bit wchar_t.
 * macOS/Linux hosts use 32-bit wchar_t.
 * Portable core code always operates on UTF-16 code units via cea_wch.
 */
#if defined(_WIN32) || defined(_WIN32_WCE)
typedef wchar_t cea_wch;
#else
typedef cea_u16 cea_wch;
#endif

#if defined(_WIN32_WCE) || defined(_WIN32)
#  if defined(CEA_BUILD_DLL)
#    define CEA_API __declspec(dllexport)
#  else
#    define CEA_API
#  endif
#  define CEA_CALL __cdecl
#else
#  define CEA_API
#  define CEA_CALL
#endif

#if defined(_MSC_VER)
#  define CEA_FORCE_INLINE __forceinline
#  define CEA_INLINE __inline
#  define CEA_MAYBE_UNUSED
#else
#  define CEA_FORCE_INLINE inline
#  define CEA_INLINE inline
#  if defined(__GNUC__) || defined(__clang__)
#    define CEA_MAYBE_UNUSED __attribute__((unused))
#  else
#    define CEA_MAYBE_UNUSED
#  endif
#endif

#define CEA_UNUSED(x) ((void)(x))
#define CEA_ARRAY_COUNT(a) (sizeof(a) / sizeof((a)[0]))

#define CEA_VERSION_MAJOR 0
#define CEA_VERSION_MINOR 1
#define CEA_VERSION_PATCH 0
#define CEA_PROTOCOL_VERSION 0x00010000U

#ifdef __cplusplus
extern "C" {
#endif

typedef enum CeaOsPlatform {
    CEA_PLATFORM_HOST_TEST     = 0,
    CEA_PLATFORM_WM2003        = 1,
    CEA_PLATFORM_WM5_WM6       = 2,
    CEA_PLATFORM_WINCE_GENERIC = 3,
    CEA_PLATFORM_WINCE6_7      = 4
} CeaOsPlatform;

typedef struct CeaPoint {
    cea_i32 x;
    cea_i32 y;
} CeaPoint;

typedef struct CeaRect {
    cea_i32 left;
    cea_i32 top;
    cea_i32 right;
    cea_i32 bottom;
} CeaRect;

static CEA_INLINE CEA_MAYBE_UNUSED cea_bool cea_rect_is_empty(const CeaRect* r) {
    if (r == 0) {
        return CEA_TRUE;
    }
    return (r->right <= r->left || r->bottom <= r->top) ? CEA_TRUE : CEA_FALSE;
}

static CEA_INLINE CEA_MAYBE_UNUSED cea_bool cea_rect_intersects(const CeaRect* a, const CeaRect* b) {
    if (a == 0 || b == 0) {
        return CEA_FALSE;
    }
    if (a->right <= b->left || b->right <= a->left) {
        return CEA_FALSE;
    }
    if (a->bottom <= b->top || b->bottom <= a->top) {
        return CEA_FALSE;
    }
    return CEA_TRUE;
}

static CEA_INLINE CEA_MAYBE_UNUSED cea_bool cea_rect_contains_pt(const CeaRect* r, cea_i32 x, cea_i32 y) {
    if (r == 0) {
        return CEA_FALSE;
    }
    return (x >= r->left && x < r->right && y >= r->top && y < r->bottom) ? CEA_TRUE : CEA_FALSE;
}

static CEA_INLINE CEA_MAYBE_UNUSED cea_bool cea_rect_intersection(const CeaRect* a, const CeaRect* b, CeaRect* out) {
    if (!cea_rect_intersects(a, b) || out == 0) {
        return CEA_FALSE;
    }
    out->left   = (a->left   > b->left)   ? a->left   : b->left;
    out->top    = (a->top    > b->top)    ? a->top    : b->top;
    out->right  = (a->right  < b->right)  ? a->right  : b->right;
    out->bottom = (a->bottom < b->bottom) ? a->bottom : b->bottom;
    return CEA_TRUE;
}

#ifdef __cplusplus
}
#endif

#endif /* CEA_TYPES_H */
