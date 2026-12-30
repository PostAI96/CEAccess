#if defined(_WIN32_WCE)

#include "cea/cea_pal.h"
#include "cea/cea_string.h"
#include <windows.h>
#include <string.h>

#ifndef SPI_GETPLATFORMTYPE
#define SPI_GETPLATFORMTYPE 257
#endif

static cea_bool g_aygshell_checked = CEA_FALSE;
static cea_bool g_has_aygshell = CEA_FALSE;

static cea_bool ProbeAygshell(void) {
    if (!g_aygshell_checked) {
        HMODULE h = LoadLibraryW(L"aygshell.dll");
        g_has_aygshell = (h != 0) ? CEA_TRUE : CEA_FALSE;
        if (h != 0) {
            FreeLibrary(h);
        }
        g_aygshell_checked = CEA_TRUE;
    }
    return g_has_aygshell;
}

extern "C" {

void cea_pal_get_os_info(CeaOsInfo* out_info) {
    OSVERSIONINFOW vi;
    wchar_t plat[64];

    if (out_info == 0) {
        return;
    }
    memset(out_info, 0, sizeof(CeaOsInfo));
    memset(&vi, 0, sizeof(vi));
    vi.dwOSVersionInfoSize = sizeof(vi);
    if (GetVersionExW(&vi)) {
        out_info->major_version = vi.dwMajorVersion;
        out_info->minor_version = vi.dwMinorVersion;
        out_info->build_number = vi.dwBuildNumber;
    }

    plat[0] = 0;
    SystemParametersInfoW(SPI_GETPLATFORMTYPE, sizeof(plat), plat, 0);
    cea_wch_to_utf8(out_info->platform_name, sizeof(out_info->platform_name), plat);

    out_info->has_aygshell = ProbeAygshell();

    if (out_info->major_version >= 6) {
        out_info->platform = CEA_PLATFORM_WINCE6_7;
    } else if (cea_stricmp(out_info->platform_name, "PocketPC") == 0 ||
               cea_stricmp(out_info->platform_name, "SmartPhone") == 0) {
        if (out_info->major_version >= 5) {
            out_info->platform = CEA_PLATFORM_WM5_WM6;
        } else {
            out_info->platform = CEA_PLATFORM_WM2003;
        }
    } else {
        out_info->platform = CEA_PLATFORM_WINCE_GENERIC;
    }
}

cea_u32 cea_pal_get_tick_ms(void) {
    return (cea_u32)GetTickCount();
}

cea_bool cea_pal_has_aygshell(void) {
    return ProbeAygshell();
}

cea_bool cea_pal_get_exe_dir(char* out_path, size_t out_cap) {
    wchar_t wpath[MAX_PATH];
    DWORD len;
    DWORD i;
    if (out_path == 0 || out_cap == 0) {
        return CEA_FALSE;
    }
    len = GetModuleFileNameW(0, wpath, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return CEA_FALSE;
    }
    for (i = len; i > 0; --i) {
        if (wpath[i - 1] == L'\\' || wpath[i - 1] == L'/') {
            wpath[i - 1] = 0;
            break;
        }
    }
    cea_wch_to_utf8(out_path, out_cap, wpath);
    return CEA_TRUE;
}

static cea_bool DirExistsW(const wchar_t* path) {
    DWORD attr = GetFileAttributesW(path);
    return (attr != 0xFFFFFFFFUL && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0) ? CEA_TRUE : CEA_FALSE;
}

cea_bool cea_pal_get_config_dir(char* out_path, size_t out_cap) {
    char exe_dir[MAX_PATH];
    wchar_t candidate[MAX_PATH];
    const wchar_t* fallbacks[2];
    size_t i;

    if (out_path == 0 || out_cap == 0) {
        return CEA_FALSE;
    }

    if (cea_pal_get_exe_dir(exe_dir, sizeof(exe_dir))) {
        cea_utf8_to_wch(candidate, MAX_PATH, exe_dir);
        cea_wcat(candidate, MAX_PATH, L"\\config");
        if (DirExistsW(candidate)) {
            cea_wch_to_utf8(out_path, out_cap, candidate);
            return CEA_TRUE;
        }
    }

    fallbacks[0] = L"\\Windows\\CEAccess";
    fallbacks[1] = L"\\Storage Card\\CEAccess";
    for (i = 0; i < 2; ++i) {
        if (DirExistsW(fallbacks[i])) {
            cea_wch_to_utf8(out_path, out_cap, fallbacks[i]);
            return CEA_TRUE;
        }
    }

    strncpy(out_path, "\\Windows\\CEAccess", out_cap - 1);
    out_path[out_cap - 1] = '\0';
    return CEA_TRUE;
}

} /* extern "C" */

namespace cea {

class RegistryWatchdogStore : public CeaWatchdogStore {
public:
    virtual bool ReadDword(const char* name, cea_u32* out_value) {
        HKEY hkey = 0;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\CEAccess\\Watchdog",
                          0, KEY_READ, &hkey) != ERROR_SUCCESS) {
            return false;
        }
        wchar_t wname[64];
        cea_ascii_to_wch(wname, 64, name);
        DWORD type = 0;
        DWORD val = 0;
        DWORD sz = sizeof(val);
        LONG rc = RegQueryValueExW(hkey, wname, 0, &type, (LPBYTE)&val, &sz);
        RegCloseKey(hkey);
        if (rc == ERROR_SUCCESS && type == REG_DWORD) {
            *out_value = (cea_u32)val;
            return true;
        }
        return false;
    }

    virtual bool WriteDword(const char* name, cea_u32 value) {
        HKEY hkey = 0;
        DWORD disp = 0;
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, L"Software\\CEAccess\\Watchdog",
                            0, 0, 0, KEY_WRITE, 0, &hkey, &disp) != ERROR_SUCCESS) {
            return false;
        }
        wchar_t wname[64];
        cea_ascii_to_wch(wname, 64, name);
        DWORD val = (DWORD)value;
        LONG rc = RegSetValueExW(hkey, wname, 0, REG_DWORD, (const BYTE*)&val, sizeof(val));
        RegCloseKey(hkey);
        return rc == ERROR_SUCCESS;
    }
};

CeaWatchdogStore* cea_pal_create_watchdog_store() {
    return new RegistryWatchdogStore();
}

void cea_pal_destroy_watchdog_store(CeaWatchdogStore* store) {
    delete store;
}

} /* namespace cea */

#endif /* _WIN32_WCE */
