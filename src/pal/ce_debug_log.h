#ifndef CEA_CE_DEBUG_LOG_H
#define CEA_CE_DEBUG_LOG_H

/*
 * Minimal append-only WinCE diagnostic logger for bring-up over a shared
 * Storage Card folder. Writes to <card-root>\ceaccess_debug.log so
 * 2577\autorun.exe, ceaccess.exe, and ceaccess_tts.exe share one log file.
 *
 * Links strictly against COREDLL.dll only.
 */

#include "cea/cea_types.h"

#if defined(_WIN32_WCE)

#include <windows.h>
#include <string.h>

static CEA_INLINE CEA_MAYBE_UNUSED wchar_t cea_log_ascii_lower_w(wchar_t c) {
    if (c >= L'A' && c <= L'Z') {
        return (wchar_t)(c + (L'a' - L'A'));
    }
    return c;
}

static CEA_INLINE CEA_MAYBE_UNUSED size_t cea_log_wlen(const wchar_t* s) {
    size_t n = 0;
    if (s == 0) {
        return 0;
    }
    while (s[n] != 0) {
        ++n;
    }
    return n;
}

static CEA_INLINE CEA_MAYBE_UNUSED size_t cea_log_slen(const char* s) {
    size_t n = 0;
    if (s == 0) {
        return 0;
    }
    while (s[n] != 0) {
        ++n;
    }
    return n;
}

static CEA_INLINE CEA_MAYBE_UNUSED size_t cea_log_append_str(char* buf, size_t cap,
                                                             size_t pos, const char* s) {
    if (s == 0 || cap == 0 || pos >= cap - 1) {
        return pos;
    }
    size_t i = 0;
    while (s[i] != '\0' && pos < cap - 1) {
        buf[pos++] = s[i++];
    }
    buf[pos] = '\0';
    return pos;
}

static CEA_INLINE CEA_MAYBE_UNUSED size_t cea_log_append_ulong(char* buf, size_t cap,
                                                               size_t pos, unsigned long v) {
    char tmp[24];
    size_t t = 0;
    if (v == 0) {
        tmp[t++] = '0';
    } else {
        while (v != 0 && t < sizeof(tmp)) {
            tmp[t++] = (char)('0' + (v % 10UL));
            v /= 10UL;
        }
    }
    while (t > 0 && pos < cap - 1) {
        buf[pos++] = tmp[--t];
    }
    if (cap > 0) {
        buf[pos < cap ? pos : cap - 1] = '\0';
    }
    return pos;
}

static CEA_INLINE CEA_MAYBE_UNUSED size_t cea_log_append_long(char* buf, size_t cap,
                                                              size_t pos, long v) {
    unsigned long uv;
    if (v < 0) {
        if (pos < cap - 1) {
            buf[pos++] = '-';
        }
        uv = (unsigned long)(-(v + 1L)) + 1UL;
    } else {
        uv = (unsigned long)v;
    }
    return cea_log_append_ulong(buf, cap, pos, uv);
}

static CEA_INLINE CEA_MAYBE_UNUSED void cea_log_get_path(wchar_t* out, size_t cap) {
    if (out == 0 || cap == 0) {
        return;
    }
    out[0] = 0;
    DWORD len = GetModuleFileNameW(0, out, (DWORD)cap);
    if (len == 0 || len >= cap) {
        out[0] = 0;
        return;
    }
    /* Strip filename */
    while (len > 0 && out[len - 1] != L'\\' && out[len - 1] != L'/') {
        --len;
    }
    while (len > 0 && (out[len - 1] == L'\\' || out[len - 1] == L'/')) {
        --len;
    }
    out[len] = 0;

    /* Strip trailing 2577 folder if present */
    if (len >= 4) {
        size_t start = len - 4;
        if ((start == 0 || out[start - 1] == L'\\' || out[start - 1] == L'/') &&
            cea_log_ascii_lower_w(out[start + 0]) == L'2' &&
            cea_log_ascii_lower_w(out[start + 1]) == L'5' &&
            cea_log_ascii_lower_w(out[start + 2]) == L'7' &&
            cea_log_ascii_lower_w(out[start + 3]) == L'7') {
            len = (DWORD)start;
            while (len > 0 && (out[len - 1] == L'\\' || out[len - 1] == L'/')) {
                --len;
            }
            out[len] = 0;
        }
    }

    const wchar_t* fname = L"\\ceaccess_debug.log";
    size_t flen = cea_log_wlen(fname);
    if ((size_t)len + flen + 1 < cap) {
        for (size_t i = 0; i < flen; ++i) {
            out[len + i] = fname[i];
        }
        out[len + flen] = 0;
    } else {
        out[0] = 0;
    }
}

static CEA_INLINE CEA_MAYBE_UNUSED void cea_ce_log(const char* tag, const char* msg) {
    wchar_t path[MAX_PATH];
    cea_log_get_path(path, MAX_PATH);
    if (path[0] == 0) {
        return;
    }

    HANDLE h = CreateFileW(path,
                           GENERIC_WRITE,
                           FILE_SHARE_READ | FILE_SHARE_WRITE,
                           0,
                           OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL,
                           0);
    if (h == INVALID_HANDLE_VALUE) {
        return;
    }

    SetFilePointer(h, 0, 0, FILE_END);

    char line[512];
    size_t pos = 0;
    line[0] = '\0';
    pos = cea_log_append_str(line, sizeof(line), pos, "[");
    pos = cea_log_append_ulong(line, sizeof(line), pos, (unsigned long)GetTickCount());
    pos = cea_log_append_str(line, sizeof(line), pos, "ms][");
    pos = cea_log_append_str(line, sizeof(line), pos, tag ? tag : "CEA");
    pos = cea_log_append_str(line, sizeof(line), pos, "] ");
    pos = cea_log_append_str(line, sizeof(line), pos, msg ? msg : "");
    pos = cea_log_append_str(line, sizeof(line), pos, "\r\n");

    DWORD written = 0;
    WriteFile(h, line, (DWORD)pos, &written, 0);
    CloseHandle(h);
}

static CEA_INLINE CEA_MAYBE_UNUSED void cea_ce_log_int(const char* tag,
                                                       const char* msg,
                                                       long val) {
    char buf[384];
    size_t pos = 0;
    buf[0] = '\0';
    pos = cea_log_append_str(buf, sizeof(buf), pos, msg ? msg : "");
    pos = cea_log_append_long(buf, sizeof(buf), pos, val);
    cea_ce_log(tag, buf);
}

static CEA_INLINE CEA_MAYBE_UNUSED void cea_ce_log_wstr(const char* tag,
                                                        const char* prefix,
                                                        const wchar_t* ws) {
    char utf8[320];
    utf8[0] = '\0';
    if (ws != 0 && ws[0] != 0) {
        WideCharToMultiByte(CP_UTF8, 0, ws, -1, utf8, (int)sizeof(utf8) - 1, 0, 0);
        utf8[sizeof(utf8) - 1] = '\0';
    }
    char buf[420];
    size_t pos = 0;
    buf[0] = '\0';
    pos = cea_log_append_str(buf, sizeof(buf), pos, prefix ? prefix : "");
    pos = cea_log_append_str(buf, sizeof(buf), pos, utf8);
    cea_ce_log(tag, buf);
}

#else

static CEA_INLINE CEA_MAYBE_UNUSED void cea_ce_log(const char* tag, const char* msg) {
    CEA_UNUSED(tag);
    CEA_UNUSED(msg);
}

static CEA_INLINE CEA_MAYBE_UNUSED void cea_ce_log_int(const char* tag,
                                                       const char* msg,
                                                       long val) {
    CEA_UNUSED(tag);
    CEA_UNUSED(msg);
    CEA_UNUSED(val);
}

static CEA_INLINE CEA_MAYBE_UNUSED void cea_ce_log_wstr(const char* tag,
                                                        const char* prefix,
                                                        const wchar_t* ws) {
    CEA_UNUSED(tag);
    CEA_UNUSED(prefix);
    CEA_UNUSED(ws);
}

#endif /* _WIN32_WCE */

#endif /* CEA_CE_DEBUG_LOG_H */
