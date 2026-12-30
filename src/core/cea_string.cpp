#include "cea/cea_string.h"
#include <string.h>

extern "C" {

size_t cea_wlen(const cea_wch* s) {
    size_t n = 0;
    if (s == 0) {
        return 0;
    }
    while (s[n] != 0) {
        ++n;
    }
    return n;
}

cea_wch* cea_wcpy(cea_wch* dst, size_t dst_cap, const cea_wch* src) {
    size_t i = 0;
    if (dst == 0 || dst_cap == 0) {
        return dst;
    }
    if (src == 0) {
        dst[0] = 0;
        return dst;
    }
    while (i + 1 < dst_cap && src[i] != 0) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = 0;
    return dst;
}

cea_wch* cea_wcat(cea_wch* dst, size_t dst_cap, const cea_wch* src) {
    size_t len;
    size_t i = 0;
    if (dst == 0 || dst_cap == 0 || src == 0) {
        return dst;
    }
    len = cea_wlen(dst);
    if (len + 1 >= dst_cap) {
        return dst;
    }
    while (len + i + 1 < dst_cap && src[i] != 0) {
        dst[len + i] = src[i];
        ++i;
    }
    dst[len + i] = 0;
    return dst;
}

int cea_wcmp(const cea_wch* a, const cea_wch* b) {
    size_t i = 0;
    if (a == 0 && b == 0) {
        return 0;
    }
    if (a == 0) {
        return -1;
    }
    if (b == 0) {
        return 1;
    }
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] != b[i]) {
            return (a[i] < b[i]) ? -1 : 1;
        }
        ++i;
    }
    if (a[i] == b[i]) {
        return 0;
    }
    return (a[i] < b[i]) ? -1 : 1;
}

cea_wch cea_wlower(cea_wch ch) {
    if (ch >= (cea_wch)'A' && ch <= (cea_wch)'Z') {
        return (cea_wch)(ch + ((cea_wch)'a' - (cea_wch)'A'));
    }
    if (ch >= 0x00C0U && ch <= 0x00D6U) {
        return (cea_wch)(ch + 0x20U);
    }
    if (ch >= 0x00D8U && ch <= 0x00DEU) {
        return (cea_wch)(ch + 0x20U);
    }
    return ch;
}

int cea_wicmp(const cea_wch* a, const cea_wch* b) {
    size_t i = 0;
    if (a == 0 && b == 0) {
        return 0;
    }
    if (a == 0) {
        return -1;
    }
    if (b == 0) {
        return 1;
    }
    while (a[i] != 0 && b[i] != 0) {
        cea_wch ca = cea_wlower(a[i]);
        cea_wch cb = cea_wlower(b[i]);
        if (ca != cb) {
            return (ca < cb) ? -1 : 1;
        }
        ++i;
    }
    if (a[i] == b[i]) {
        return 0;
    }
    return (a[i] < b[i]) ? -1 : 1;
}

int cea_wnicmp(const cea_wch* a, const cea_wch* b, size_t n) {
    size_t i = 0;
    if (n == 0) {
        return 0;
    }
    if (a == 0 && b == 0) {
        return 0;
    }
    if (a == 0) {
        return -1;
    }
    if (b == 0) {
        return 1;
    }
    while (i < n && a[i] != 0 && b[i] != 0) {
        cea_wch ca = cea_wlower(a[i]);
        cea_wch cb = cea_wlower(b[i]);
        if (ca != cb) {
            return (ca < cb) ? -1 : 1;
        }
        ++i;
    }
    if (i == n || a[i] == b[i]) {
        return 0;
    }
    return (a[i] < b[i]) ? -1 : 1;
}

const cea_wch* cea_wstr(const cea_wch* haystack, const cea_wch* needle) {
    size_t i;
    size_t j;
    if (haystack == 0 || needle == 0) {
        return 0;
    }
    if (needle[0] == 0) {
        return haystack;
    }
    for (i = 0; haystack[i] != 0; ++i) {
        j = 0;
        while (needle[j] != 0 && haystack[i + j] == needle[j]) {
            ++j;
        }
        if (needle[j] == 0) {
            return haystack + i;
        }
    }
    return 0;
}

size_t cea_ascii_to_wch(cea_wch* dst, size_t dst_cap, const char* src) {
    size_t i = 0;
    if (dst == 0 || dst_cap == 0) {
        return 0;
    }
    if (src == 0) {
        dst[0] = 0;
        return 0;
    }
    while (i + 1 < dst_cap && src[i] != '\0') {
        dst[i] = (cea_wch)(cea_u8)src[i];
        ++i;
    }
    dst[i] = 0;
    return i;
}

size_t cea_utf8_to_wch(cea_wch* dst, size_t dst_cap, const char* src) {
    size_t si = 0;
    size_t di = 0;
    if (dst == 0 || dst_cap == 0) {
        return 0;
    }
    if (src == 0) {
        dst[0] = 0;
        return 0;
    }
    while (src[si] != '\0' && di + 1 < dst_cap) {
        cea_u8 b0 = (cea_u8)src[si];
        cea_u32 cp = 0;
        if (b0 < 0x80U) {
            cp = b0;
            si += 1;
        } else if ((b0 & 0xE0U) == 0xC0U && (src[si + 1] & 0xC0) == 0x80) {
            cp = ((cea_u32)(b0 & 0x1FU) << 6) | (cea_u32)((cea_u8)src[si + 1] & 0x3FU);
            si += 2;
        } else if ((b0 & 0xF0U) == 0xE0U &&
                   (src[si + 1] & 0xC0) == 0x80 &&
                   (src[si + 2] & 0xC0) == 0x80) {
            cp = ((cea_u32)(b0 & 0x0FU) << 12) |
                 ((cea_u32)((cea_u8)src[si + 1] & 0x3FU) << 6) |
                 (cea_u32)((cea_u8)src[si + 2] & 0x3FU);
            si += 3;
        } else if ((b0 & 0xF8U) == 0xF0U &&
                   (src[si + 1] & 0xC0) == 0x80 &&
                   (src[si + 2] & 0xC0) == 0x80 &&
                   (src[si + 3] & 0xC0) == 0x80) {
            cp = ((cea_u32)(b0 & 0x07U) << 18) |
                 ((cea_u32)((cea_u8)src[si + 1] & 0x3FU) << 12) |
                 ((cea_u32)((cea_u8)src[si + 2] & 0x3FU) << 6) |
                 (cea_u32)((cea_u8)src[si + 3] & 0x3FU);
            si += 4;
        } else {
            cp = 0xFFFDUL;
            si += 1;
        }

        if (cp <= 0xFFFFUL) {
            dst[di++] = (cea_wch)cp;
        } else if (di + 2 < dst_cap) {
            cp -= 0x10000UL;
            dst[di++] = (cea_wch)(0xD800UL + (cp >> 10));
            dst[di++] = (cea_wch)(0xDC00UL + (cp & 0x3FFUL));
        } else {
            break;
        }
    }
    dst[di] = 0;
    return di;
}

size_t cea_wch_to_utf8(char* dst, size_t dst_cap, const cea_wch* src) {
    size_t si = 0;
    size_t di = 0;
    if (dst == 0 || dst_cap == 0) {
        return 0;
    }
    if (src == 0) {
        dst[0] = '\0';
        return 0;
    }
    while (src[si] != 0) {
        cea_u32 cp = (cea_u32)(cea_u16)src[si++];
        if (cp >= 0xD800UL && cp <= 0xDBFFUL && src[si] != 0) {
            cea_u32 lo = (cea_u32)(cea_u16)src[si];
            if (lo >= 0xDC00UL && lo <= 0xDFFFUL) {
                ++si;
                cp = 0x10000UL + (((cp - 0xD800UL) << 10) | (lo - 0xDC00UL));
            }
        }
        if (cp < 0x80UL) {
            if (di + 2 > dst_cap) break;
            dst[di++] = (char)cp;
        } else if (cp < 0x800UL) {
            if (di + 3 > dst_cap) break;
            dst[di++] = (char)(0xC0UL | (cp >> 6));
            dst[di++] = (char)(0x80UL | (cp & 0x3FUL));
        } else if (cp < 0x10000UL) {
            if (di + 4 > dst_cap) break;
            dst[di++] = (char)(0xE0UL | (cp >> 12));
            dst[di++] = (char)(0x80UL | ((cp >> 6) & 0x3FUL));
            dst[di++] = (char)(0x80UL | (cp & 0x3FUL));
        } else {
            if (di + 5 > dst_cap) break;
            dst[di++] = (char)(0xF0UL | (cp >> 18));
            dst[di++] = (char)(0x80UL | ((cp >> 12) & 0x3FUL));
            dst[di++] = (char)(0x80UL | ((cp >> 6) & 0x3FUL));
            dst[di++] = (char)(0x80UL | (cp & 0x3FUL));
        }
    }
    dst[di] = '\0';
    return di;
}

size_t cea_u32_to_wch(cea_wch* dst, size_t dst_cap, cea_u32 value) {
    cea_wch rev[16];
    size_t n = 0;
    size_t out = 0;
    if (dst == 0 || dst_cap == 0) {
        return 0;
    }
    if (value == 0) {
        if (dst_cap >= 2) {
            dst[0] = (cea_wch)'0';
            dst[1] = 0;
            return 1;
        }
        dst[0] = 0;
        return 0;
    }
    while (value > 0 && n < 16) {
        rev[n++] = (cea_wch)('0' + (value % 10U));
        value /= 10U;
    }
    while (n > 0 && out + 1 < dst_cap) {
        dst[out++] = rev[--n];
    }
    dst[out] = 0;
    return out;
}

size_t cea_i32_to_wch(cea_wch* dst, size_t dst_cap, cea_i32 value) {
    size_t pos = 0;
    cea_u32 mag;
    if (dst == 0 || dst_cap == 0) {
        return 0;
    }
    if (value < 0) {
        if (dst_cap < 2) {
            dst[0] = 0;
            return 0;
        }
        dst[pos++] = (cea_wch)'-';
        mag = (cea_u32)(-(value + 1)) + 1U;
    } else {
        mag = (cea_u32)value;
    }
    return pos + cea_u32_to_wch(dst + pos, dst_cap - pos, mag);
}

static int cea_is_wspace(cea_wch c) {
    return (c == ' ' || c == '\t' || c == '\r' || c == '\n') ? 1 : 0;
}

void cea_wtrim(cea_wch* s) {
    size_t len;
    size_t start = 0;
    size_t i;
    if (s == 0) {
        return;
    }
    len = cea_wlen(s);
    while (start < len && cea_is_wspace(s[start])) {
        ++start;
    }
    while (len > start && cea_is_wspace(s[len - 1])) {
        --len;
    }
    if (start > 0) {
        for (i = 0; i < len - start; ++i) {
            s[i] = s[start + i];
        }
    }
    s[len - start] = 0;
}

static char cea_alower(char c) {
    if (c >= 'A' && c <= 'Z') {
        return (char)(c + ('a' - 'A'));
    }
    return c;
}

int cea_stricmp(const char* a, const char* b) {
    size_t i = 0;
    if (a == 0 && b == 0) return 0;
    if (a == 0) return -1;
    if (b == 0) return 1;
    while (a[i] != '\0' && b[i] != '\0') {
        char ca = cea_alower(a[i]);
        char cb = cea_alower(b[i]);
        if (ca != cb) {
            return ((unsigned char)ca < (unsigned char)cb) ? -1 : 1;
        }
        ++i;
    }
    if (a[i] == b[i]) return 0;
    return ((unsigned char)a[i] < (unsigned char)b[i]) ? -1 : 1;
}

int cea_strnicmp(const char* a, const char* b, size_t n) {
    size_t i = 0;
    if (n == 0) return 0;
    if (a == 0 && b == 0) return 0;
    if (a == 0) return -1;
    if (b == 0) return 1;
    while (i < n && a[i] != '\0' && b[i] != '\0') {
        char ca = cea_alower(a[i]);
        char cb = cea_alower(b[i]);
        if (ca != cb) {
            return ((unsigned char)ca < (unsigned char)cb) ? -1 : 1;
        }
        ++i;
    }
    if (i == n || a[i] == b[i]) return 0;
    return ((unsigned char)a[i] < (unsigned char)b[i]) ? -1 : 1;
}

} /* extern "C" */

namespace cea {

WString wfrom_ascii(const char* s) {
    WString out;
    if (s == 0) {
        return out;
    }
    size_t len = strlen(s);
    out.reserve(len);
    for (size_t i = 0; i < len; ++i) {
        out.push_back((cea_wch)(cea_u8)s[i]);
    }
    return out;
}

WString wfrom_utf8(const char* s) {
    WString out;
    if (s == 0) {
        return out;
    }
    size_t cap = strlen(s) + 1;
    cea_wch* buf = new cea_wch[cap];
    size_t n = cea_utf8_to_wch(buf, cap, s);
    out.assign(buf, n);
    delete[] buf;
    return out;
}

std::string wto_utf8(const cea_wch* s) {
    if (s == 0) {
        return std::string();
    }
    size_t cap = cea_wlen(s) * 4 + 1;
    char* buf = new char[cap];
    size_t n = cea_wch_to_utf8(buf, cap, s);
    std::string out(buf, n);
    delete[] buf;
    return out;
}

std::string wto_utf8(const WString& s) {
    return wto_utf8(s.c_str());
}

WString wtrim_copy(const WString& s) {
    size_t start = 0;
    size_t end = s.size();
    while (start < end && cea_is_wspace(s[start])) {
        ++start;
    }
    while (end > start && cea_is_wspace(s[end - 1])) {
        --end;
    }
    return s.substr(start, end - start);
}

WString wlower_copy(const WString& s) {
    WString out(s);
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = cea_wlower(out[i]);
    }
    return out;
}

WString wi32(cea_i32 value) {
    cea_wch buf[32];
    cea_i32_to_wch(buf, CEA_ARRAY_COUNT(buf), value);
    return WString(buf);
}

bool wequals_icase(const WString& a, const WString& b) {
    return cea_wicmp(a.c_str(), b.c_str()) == 0;
}

} /* namespace cea */
