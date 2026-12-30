#if defined(_WIN32_WCE)

/*
 * CEAccess Storage Card AutoRun launcher (2577\autorun.exe).
 *
 * Windows Mobile automatically invokes:
 *   \Storage Card\2577\autorun.exe install    (when card is inserted/mounted)
 *   \Storage Card\2577\autorun.exe uninstall  (when card is removed)
 *
 * Generic Windows CE shells may also invoke \Storage Card\AutoRun.exe with
 * an empty command line.
 *
 * Links strictly against COREDLL.dll only.
 */

#include "cea/cea_tts_proto.h"
#include "cea/cea_types.h"
#include "../pal/ce_debug_log.h"

#include <windows.h>

static wchar_t AsciiLowerW(wchar_t c) {
    if (c >= L'A' && c <= L'Z') {
        return (wchar_t)(c + (L'a' - L'A'));
    }
    return c;
}

static size_t StrLenW(const wchar_t* s) {
    size_t n = 0;
    if (s == 0) {
        return 0;
    }
    while (s[n] != 0) {
        ++n;
    }
    return n;
}

static void CopyStrW(wchar_t* dst, size_t dst_cap, const wchar_t* src) {
    if (dst_cap == 0) {
        return;
    }
    size_t i = 0;
    if (src != 0) {
        while (i + 1 < dst_cap && src[i] != 0) {
            dst[i] = src[i];
            ++i;
        }
    }
    dst[i] = 0;
}

static bool AppendStrW(wchar_t* dst, size_t dst_cap, const wchar_t* src) {
    size_t len = StrLenW(dst);
    if (len >= dst_cap || src == 0) {
        return false;
    }
    size_t i = 0;
    while (src[i] != 0) {
        if (len + 1 >= dst_cap) {
            dst[len] = 0;
            return false;
        }
        dst[len++] = src[i++];
    }
    dst[len] = 0;
    return true;
}

static bool ContainsAsciiInsensitiveW(const wchar_t* haystack, const wchar_t* needle) {
    if (haystack == 0 || needle == 0 || needle[0] == 0) {
        return false;
    }
    size_t nlen = StrLenW(needle);
    for (size_t i = 0; haystack[i] != 0; ++i) {
        size_t j = 0;
        while (j < nlen && haystack[i + j] != 0 &&
               AsciiLowerW(haystack[i + j]) == AsciiLowerW(needle[j])) {
            ++j;
        }
        if (j == nlen) {
            return true;
        }
    }
    return false;
}

static bool EndsWithComponentW(const wchar_t* dir, const wchar_t* comp) {
    size_t dlen = StrLenW(dir);
    size_t clen = StrLenW(comp);
    if (dlen < clen) {
        return false;
    }
    size_t start = dlen - clen;
    if (start > 0 && dir[start - 1] != L'\\' && dir[start - 1] != L'/') {
        return false;
    }
    for (size_t i = 0; i < clen; ++i) {
        if (AsciiLowerW(dir[start + i]) != AsciiLowerW(comp[i])) {
            return false;
        }
    }
    return true;
}

static void StripTrailingSeparatorsW(wchar_t* path) {
    size_t len = StrLenW(path);
    while (len > 0 && (path[len - 1] == L'\\' || path[len - 1] == L'/')) {
        path[--len] = 0;
    }
}

static void StripLastComponentW(wchar_t* path) {
    StripTrailingSeparatorsW(path);
    size_t len = StrLenW(path);
    while (len > 0 && path[len - 1] != L'\\' && path[len - 1] != L'/') {
        --len;
    }
    path[len] = 0;
    StripTrailingSeparatorsW(path);
}

static bool FileExistsW(const wchar_t* path) {
    DWORD attr = GetFileAttributesW(path);
    if (attr == 0xFFFFFFFFUL) {
        return false;
    }
    return (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

static bool BuildCandidatePathW(wchar_t* out, size_t cap,
                                const wchar_t* root, const wchar_t* rel) {
    CopyStrW(out, cap, root);
    StripTrailingSeparatorsW(out);
    if (!AppendStrW(out, cap, L"\\")) {
        return false;
    }
    return AppendStrW(out, cap, rel);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nShow) {
    CEA_UNUSED(hInst);
    CEA_UNUSED(hPrev);
    CEA_UNUSED(nShow);

    cea_ce_log_wstr("AUTORUN", "Started cmd=", lpCmdLine ? lpCmdLine : L"");

    if (ContainsAsciiInsensitiveW(lpCmdLine, L"uninstall")) {
        cea_ce_log("AUTORUN", "Handling uninstall");
        HWND main_wnd = FindWindowW(L"CEAccessMainWnd", 0);
        if (main_wnd != 0) {
            PostMessageW(main_wnd, WM_CLOSE, 0, 0);
        }
        HWND tts_wnd = FindWindowW(L"CEAccessTtsServerWnd", 0);
        if (tts_wnd != 0) {
            PostMessageW(tts_wnd, CEA_TTS_MSG_SHUTDOWN, 0, 0);
        }
        return 0;
    }

    /* Already running: nothing to do. */
    if (FindWindowW(L"CEAccessMainWnd", 0) != 0) {
        cea_ce_log("AUTORUN", "CEAccessMainWnd already running; exiting");
        return 0;
    }

    wchar_t root[MAX_PATH];
    root[0] = 0;
    DWORD got = GetModuleFileNameW(0, root, MAX_PATH);
    if (got == 0 || got >= MAX_PATH) {
        cea_ce_log("AUTORUN", "GetModuleFileNameW failed");
        return 0;
    }

    /* Remove autorun.exe filename, then strip trailing 2577 folder if present. */
    StripLastComponentW(root);
    if (EndsWithComponentW(root, L"2577")) {
        StripLastComponentW(root);
    }

    wchar_t candidate[MAX_PATH];
    bool found = false;
    if (BuildCandidatePathW(candidate, MAX_PATH, root, L"ceaccess.exe") &&
        FileExistsW(candidate)) {
        found = true;
    } else if (BuildCandidatePathW(candidate, MAX_PATH, root, L"CEAccess\\ceaccess.exe") &&
               FileExistsW(candidate)) {
        found = true;
    }

    if (!found) {
        cea_ce_log_wstr("AUTORUN", "ceaccess.exe not found under root=", root);
        return 0;
    }

    cea_ce_log_wstr("AUTORUN", "Launching: ", candidate);

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);

    if (CreateProcessW(candidate, 0, 0, 0, FALSE, 0, 0, 0, &si, &pi)) {
        cea_ce_log("AUTORUN", "CreateProcessW OK");
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        cea_ce_log_int("AUTORUN", "CreateProcessW FAILED err=", (long)GetLastError());
    }
    return 0;
}

#endif /* _WIN32_WCE */
