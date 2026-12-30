#ifndef CEA_WATCHDOG_H
#define CEA_WATCHDOG_H

/*
 * Safe-boot crash-loop watchdog for optional WinCE proxy drivers.
 * Automatically disables low-level hooks if repeated boots fail to confirm
 * that the shell started cleanly.
 */

#include "cea/cea_types.h"

#define CEA_WATCHDOG_DEFAULT_MAX_FAILED_BOOTS 2U
#define CEA_WATCHDOG_REG_KEY_A "Software\\CEAccess\\Watchdog"

#ifdef __cplusplus

namespace cea {

class CeaWatchdogStore {
public:
    virtual ~CeaWatchdogStore() {}
    virtual bool ReadDword(const char* name, cea_u32* out_value) = 0;
    virtual bool WriteDword(const char* name, cea_u32 value) = 0;
};

class MemoryWatchdogStore : public CeaWatchdogStore {
public:
    MemoryWatchdogStore();
    virtual bool ReadDword(const char* name, cea_u32* out_value);
    virtual bool WriteDword(const char* name, cea_u32 value);

    cea_u32 failed_boots;
    cea_u32 safe_lock;
    cea_u32 boot_confirmed;
};

class BootWatchdog {
public:
    explicit BootWatchdog(CeaWatchdogStore* store,
                          cea_u32 max_failed_boots = CEA_WATCHDOG_DEFAULT_MAX_FAILED_BOOTS);

    /*
     * Called early in proxy driver initialization (before activating hooks).
     * Returns true if hooks are permitted to activate; false if SafeLock is
     * engaged or threshold was just exceeded.
     */
    bool OnDriverBootAttempt();

    /*
     * Called by ceaccess.exe once the shell is confirmed responsive.
     * Clears FailedBoots and marks BootConfirmed = 1.
     */
    void OnShellBootConfirmed();

    bool ShouldEnableHooks() const;
    bool IsSafeLocked() const;
    cea_u32 GetFailedBoots() const;

    /* Explicit operator reset (e.g. ceaccess_ctl.exe --watchdog-reset) */
    void ResetSafeLock();

private:
    CeaWatchdogStore* store_;
    cea_u32 max_failed_boots_;
};

} /* namespace cea */

#endif /* __cplusplus */

#endif /* CEA_WATCHDOG_H */
