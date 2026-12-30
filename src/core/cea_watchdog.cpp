#include "cea/cea_watchdog.h"
#include <string.h>

namespace cea {

static const char* const kFailedBootsKey = "FailedBoots";
static const char* const kSafeLockKey = "SafeLock";
static const char* const kBootConfirmedKey = "BootConfirmed";

MemoryWatchdogStore::MemoryWatchdogStore()
    : failed_boots(0),
      safe_lock(0),
      boot_confirmed(0) {}

bool MemoryWatchdogStore::ReadDword(const char* name, cea_u32* out_value) {
    if (name == 0 || out_value == 0) {
        return false;
    }
    if (strcmp(name, kFailedBootsKey) == 0) {
        *out_value = failed_boots;
        return true;
    }
    if (strcmp(name, kSafeLockKey) == 0) {
        *out_value = safe_lock;
        return true;
    }
    if (strcmp(name, kBootConfirmedKey) == 0) {
        *out_value = boot_confirmed;
        return true;
    }
    return false;
}

bool MemoryWatchdogStore::WriteDword(const char* name, cea_u32 value) {
    if (name == 0) {
        return false;
    }
    if (strcmp(name, kFailedBootsKey) == 0) {
        failed_boots = value;
        return true;
    }
    if (strcmp(name, kSafeLockKey) == 0) {
        safe_lock = value;
        return true;
    }
    if (strcmp(name, kBootConfirmedKey) == 0) {
        boot_confirmed = value;
        return true;
    }
    return false;
}

BootWatchdog::BootWatchdog(CeaWatchdogStore* store, cea_u32 max_failed_boots)
    : store_(store),
      max_failed_boots_(max_failed_boots == 0 ? CEA_WATCHDOG_DEFAULT_MAX_FAILED_BOOTS : max_failed_boots) {}

bool BootWatchdog::OnDriverBootAttempt() {
    if (store_ == 0) {
        return false;
    }

    cea_u32 safe_lock = 0;
    store_->ReadDword(kSafeLockKey, &safe_lock);
    if (safe_lock != 0) {
        return false;
    }

    cea_u32 failed = 0;
    store_->ReadDword(kFailedBootsKey, &failed);
    cea_u32 next_failed = failed + 1U;

    store_->WriteDword(kBootConfirmedKey, 0U);
    store_->WriteDword(kFailedBootsKey, next_failed);

    if (next_failed >= max_failed_boots_) {
        store_->WriteDword(kSafeLockKey, 1U);
        return false;
    }
    return true;
}

void BootWatchdog::OnShellBootConfirmed() {
    if (store_ == 0) {
        return;
    }
    store_->WriteDword(kFailedBootsKey, 0U);
    store_->WriteDword(kBootConfirmedKey, 1U);
}

bool BootWatchdog::ShouldEnableHooks() const {
    return !IsSafeLocked();
}

bool BootWatchdog::IsSafeLocked() const {
    if (store_ == 0) {
        return true;
    }
    cea_u32 safe_lock = 0;
    store_->ReadDword(kSafeLockKey, &safe_lock);
    return safe_lock != 0;
}

cea_u32 BootWatchdog::GetFailedBoots() const {
    if (store_ == 0) {
        return 0;
    }
    cea_u32 failed = 0;
    store_->ReadDword(kFailedBootsKey, &failed);
    return failed;
}

void BootWatchdog::ResetSafeLock() {
    if (store_ == 0) {
        return;
    }
    store_->WriteDword(kSafeLockKey, 0U);
    store_->WriteDword(kFailedBootsKey, 0U);
    store_->WriteDword(kBootConfirmedKey, 0U);
}

} /* namespace cea */
