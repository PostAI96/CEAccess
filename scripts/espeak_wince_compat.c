#if defined(_WIN32_WCE)

/*
 * Minimal Windows CE runtime shims for libespeak-ng 1.52.0 under arm-mingw32ce.
 * Only compiled into espeak-ng.dll; avoids desktop-only POSIX/CRT calls.
 */

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <sys/stat.h>

static int g_cea_errno = 0;

/* Some mingw32ce builds lack _errno() or errno symbol in coredll.dll */
int* __cdecl _errno(void) {
    return &g_cea_errno;
}

static int utf8_to_wide(const char* src, wchar_t* dst, int dst_cap) {
    if (src == 0 || dst == 0 || dst_cap <= 0) {
        return 0;
    }
    return MultiByteToWideChar(CP_UTF8, 0, src, -1, dst, dst_cap);
}

int stat(const char* path, struct stat* st) {
    wchar_t wpath[MAX_PATH];
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (path == 0 || st == 0) {
        g_cea_errno = EINVAL;
        return -1;
    }
    memset(st, 0, sizeof(*st));
    if (utf8_to_wide(path, wpath, MAX_PATH) == 0) {
        g_cea_errno = ENOENT;
        return -1;
    }
    if (!GetFileAttributesExW(wpath, GetFileExInfoStandard, &fad)) {
        g_cea_errno = ENOENT;
        return -1;
    }
    if ((fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        st->st_mode = _S_IFDIR | 0755;
    } else {
        st->st_mode = _S_IFREG | 0644;
    }
    st->st_size = (off_t)fad.nFileSizeLow;
    return 0;
}

char* setlocale(int category, const char* locale) {
    (void)category;
    (void)locale;
    return (char*)"C";
}

char* strerror(int errnum) {
    switch (errnum) {
        case 0:      return (char*)"Success";
        case ENOENT: return (char*)"No such file or directory";
        case EACCES: return (char*)"Permission denied";
        case EISDIR: return (char*)"Is a directory";
        case EINVAL: return (char*)"Invalid argument";
        case ENOMEM: return (char*)"Out of memory";
        default:     return (char*)"Error";
    }
}

int strerror_r(int errnum, char* buf, size_t buflen) {
    const char* msg = strerror(errnum);
    if (buf == 0 || buflen == 0) {
        return EINVAL;
    }
    strncpy(buf, msg, buflen - 1);
    buf[buflen - 1] = '\0';
    return 0;
}

int remove(const char* path) {
    wchar_t wpath[MAX_PATH];
    if (path == 0 || utf8_to_wide(path, wpath, MAX_PATH) == 0) {
        return -1;
    }
    return DeleteFileW(wpath) ? 0 : -1;
}

int unlink(const char* path) {
    return remove(path);
}

void rewind(FILE* stream) {
    if (stream != 0) {
        fseek(stream, 0L, SEEK_SET);
    }
}

char* tmpnam(char* s) {
    (void)s;
    return 0;
}

static void convert_find_data(const WIN32_FIND_DATAW* src, WIN32_FIND_DATAA* dst) {
    memset(dst, 0, sizeof(*dst));
    dst->dwFileAttributes = src->dwFileAttributes;
    dst->ftCreationTime = src->ftCreationTime;
    dst->ftLastAccessTime = src->ftLastAccessTime;
    dst->ftLastWriteTime = src->ftLastWriteTime;
    dst->nFileSizeHigh = src->nFileSizeHigh;
    dst->nFileSizeLow = src->nFileSizeLow;
    WideCharToMultiByte(CP_UTF8, 0, src->cFileName, -1, dst->cFileName, MAX_PATH, 0, 0);
}

HANDLE WINAPI FindFirstFileA(LPCSTR lpFileName, LPWIN32_FIND_DATAA lpFindFileData) {
    wchar_t wpath[MAX_PATH];
    WIN32_FIND_DATAW wfd;
    HANDLE h;
    if (lpFileName == 0 || lpFindFileData == 0) {
        return INVALID_HANDLE_VALUE;
    }
    if (utf8_to_wide(lpFileName, wpath, MAX_PATH) == 0) {
        return INVALID_HANDLE_VALUE;
    }
    h = FindFirstFileW(wpath, &wfd);
    if (h != INVALID_HANDLE_VALUE) {
        convert_find_data(&wfd, lpFindFileData);
    }
    return h;
}

BOOL WINAPI FindNextFileA(HANDLE hFindFile, LPWIN32_FIND_DATAA lpFindFileData) {
    WIN32_FIND_DATAW wfd;
    if (lpFindFileData == 0) {
        return FALSE;
    }
    if (!FindNextFileW(hFindFile, &wfd)) {
        return FALSE;
    }
    convert_find_data(&wfd, lpFindFileData);
    return TRUE;
}

LONG WINAPI RegOpenKeyExA(HKEY hKey, LPCSTR lpSubKey, DWORD ulOptions, REGSAM samDesired, PHKEY phkResult) {
    (void)hKey; (void)lpSubKey; (void)ulOptions; (void)samDesired; (void)phkResult;
    return ERROR_FILE_NOT_FOUND;
}

LONG WINAPI RegQueryValueExA(HKEY hKey, LPCSTR lpValueName, LPDWORD lpReserved, LPDWORD lpType, LPBYTE lpData, LPDWORD lpcbData) {
    (void)hKey; (void)lpValueName; (void)lpReserved; (void)lpType; (void)lpData; (void)lpcbData;
    return ERROR_FILE_NOT_FOUND;
}

#endif /* _WIN32_WCE */
