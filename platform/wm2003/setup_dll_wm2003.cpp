#if defined(_WIN32_WCE)

/*
 * CEAccess Setup DLL for Pocket PC / Windows Mobile 2003 (WinCE 4.2, ARMv4).
 */

#include <windows.h>
#include <ce_setup.h>

static void BackupDriverValue(const wchar_t* subkey, const wchar_t* fallback) {
    HKEY hkey = 0;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, subkey, 0, KEY_READ | KEY_WRITE, &hkey) != ERROR_SUCCESS) {
        return;
    }
    wchar_t buf[MAX_PATH];
    DWORD type = 0;
    DWORD sz = sizeof(buf);
    if (RegQueryValueExW(hkey, L"OrigDriverName", 0, &type, (LPBYTE)buf, &sz) != ERROR_SUCCESS) {
        sz = sizeof(buf);
        if (RegQueryValueExW(hkey, L"DriverName", 0, &type, (LPBYTE)buf, &sz) != ERROR_SUCCESS) {
            wcscpy(buf, fallback);
        }
        RegSetValueExW(hkey, L"OrigDriverName", 0, REG_SZ,
                       (const BYTE*)buf, (DWORD)((wcslen(buf) + 1) * sizeof(wchar_t)));
    }
    RegCloseKey(hkey);
}

static void RestoreDriverValue(const wchar_t* subkey) {
    HKEY hkey = 0;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, subkey, 0, KEY_READ | KEY_WRITE, &hkey) != ERROR_SUCCESS) {
        return;
    }
    wchar_t buf[MAX_PATH];
    DWORD type = 0;
    DWORD sz = sizeof(buf);
    if (RegQueryValueExW(hkey, L"OrigDriverName", 0, &type, (LPBYTE)buf, &sz) == ERROR_SUCCESS) {
        RegSetValueExW(hkey, L"DriverName", 0, REG_SZ,
                       (const BYTE*)buf, (DWORD)((wcslen(buf) + 1) * sizeof(wchar_t)));
        RegDeleteValueW(hkey, L"OrigDriverName");
    }
    RegCloseKey(hkey);
}

extern "C" {

codeINSTALL_INIT Install_Init(HWND hwndParent, BOOL fFirstCall,
                              BOOL fPreviouslyInstalled, LPCTSTR pszInstallDir) {
    (void)hwndParent; (void)fFirstCall; (void)fPreviouslyInstalled; (void)pszInstallDir;
    return codeINSTALL_INIT_CONTINUE;
}

codeINSTALL_EXIT Install_Exit(HWND hwndParent, LPCTSTR pszInstallDir,
                              WORD cFailedDirs, WORD cFailedFiles,
                              WORD cFailedRegKeys, WORD cFailedRegVals,
                              WORD cFailedShortcuts) {
    (void)hwndParent; (void)pszInstallDir;
    (void)cFailedDirs; (void)cFailedFiles;
    (void)cFailedRegKeys; (void)cFailedRegVals; (void)cFailedShortcuts;
    BackupDriverValue(L"HARDWARE\\DEVICEMAP\\TOUCH", L"touch.dll");
    BackupDriverValue(L"HARDWARE\\DEVICEMAP\\KEYBD", L"keybddr.dll");
    return codeINSTALL_EXIT_DONE;
}

codeUNINSTALL_INIT Uninstall_Init(HWND hwndParent, LPCTSTR pszInstallDir) {
    (void)hwndParent; (void)pszInstallDir;
    RestoreDriverValue(L"HARDWARE\\DEVICEMAP\\TOUCH");
    RestoreDriverValue(L"HARDWARE\\DEVICEMAP\\KEYBD");
    return codeUNINSTALL_INIT_CONTINUE;
}

codeUNINSTALL_EXIT Uninstall_Exit(HWND hwndParent) {
    (void)hwndParent;
    return codeUNINSTALL_EXIT_DONE;
}

} /* extern "C" */

#endif /* _WIN32_WCE */
