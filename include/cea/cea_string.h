#ifndef CEA_STRING_H
#define CEA_STRING_H

/*
 * Portable UTF-16 (cea_wch) string utilities for WinCE and host builds.
 */

#include "cea/cea_types.h"

#ifdef __cplusplus
extern "C" {
#endif

size_t cea_wlen(const cea_wch* s);
cea_wch* cea_wcpy(cea_wch* dst, size_t dst_cap, const cea_wch* src);
cea_wch* cea_wcat(cea_wch* dst, size_t dst_cap, const cea_wch* src);
int cea_wcmp(const cea_wch* a, const cea_wch* b);
int cea_wicmp(const cea_wch* a, const cea_wch* b);
int cea_wnicmp(const cea_wch* a, const cea_wch* b, size_t n);
cea_wch cea_wlower(cea_wch ch);
const cea_wch* cea_wstr(const cea_wch* haystack, const cea_wch* needle);

/* ASCII / UTF-8 <-> UTF-16 (cea_wch) conversion helpers */
size_t cea_ascii_to_wch(cea_wch* dst, size_t dst_cap, const char* src);
size_t cea_utf8_to_wch(cea_wch* dst, size_t dst_cap, const char* src);
size_t cea_wch_to_utf8(char* dst, size_t dst_cap, const cea_wch* src);

/* Integer formatting into cea_wch buffer */
size_t cea_i32_to_wch(cea_wch* dst, size_t dst_cap, cea_i32 value);
size_t cea_u32_to_wch(cea_wch* dst, size_t dst_cap, cea_u32 value);

/* Trimming whitespace in place */
void cea_wtrim(cea_wch* s);

/* Portable ASCII case-insensitive compare */
int cea_stricmp(const char* a, const char* b);
int cea_strnicmp(const char* a, const char* b, size_t n);

#ifdef __cplusplus
}

#include <string>
#if !defined(_WIN32) && !defined(_WIN32_WCE)
#include <wchar.h>
#endif

namespace cea {

#if defined(_WIN32) || defined(_WIN32_WCE)
typedef std::basic_string<cea_wch> WString;
#else
struct WCharTraits {
    typedef cea_wch        char_type;
    typedef int            int_type;
    typedef std::streamoff off_type;
    typedef std::streampos pos_type;
    typedef mbstate_t      state_type;

    static void assign(char_type& r, const char_type& a) { r = a; }
    static bool eq(const char_type& a, const char_type& b) { return a == b; }
    static bool lt(const char_type& a, const char_type& b) { return a < b; }

    static int compare(const char_type* a, const char_type* b, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            if (a[i] != b[i]) {
                return (a[i] < b[i]) ? -1 : 1;
            }
        }
        return 0;
    }

    static size_t length(const char_type* s) {
        return cea_wlen(s);
    }

    static const char_type* find(const char_type* s, size_t n, const char_type& a) {
        for (size_t i = 0; i < n; ++i) {
            if (s[i] == a) {
                return s + i;
            }
        }
        return 0;
    }

    static char_type* move(char_type* dst, const char_type* src, size_t n) {
        if (n == 0 || dst == src) return dst;
        if (dst < src) {
            for (size_t i = 0; i < n; ++i) dst[i] = src[i];
        } else {
            for (size_t i = n; i > 0; --i) dst[i - 1] = src[i - 1];
        }
        return dst;
    }

    static char_type* copy(char_type* dst, const char_type* src, size_t n) {
        for (size_t i = 0; i < n; ++i) dst[i] = src[i];
        return dst;
    }

    static char_type* assign(char_type* dst, size_t n, char_type a) {
        for (size_t i = 0; i < n; ++i) dst[i] = a;
        return dst;
    }

    static int_type not_eof(int_type c) { return (c == eof()) ? 0 : c; }
    static char_type to_char_type(int_type c) { return (char_type)c; }
    static int_type to_int_type(char_type c) { return (int_type)c; }
    static bool eq_int_type(int_type a, int_type b) { return a == b; }
    static int_type eof() { return -1; }
};

typedef std::basic_string<cea_wch, WCharTraits> WString;
#endif

WString wfrom_ascii(const char* s);
WString wfrom_utf8(const char* s);
std::string wto_utf8(const WString& s);
std::string wto_utf8(const cea_wch* s);
WString wtrim_copy(const WString& s);
WString wlower_copy(const WString& s);
WString wi32(cea_i32 value);
bool wequals_icase(const WString& a, const WString& b);

} /* namespace cea */

#endif /* __cplusplus */

#endif /* CEA_STRING_H */
