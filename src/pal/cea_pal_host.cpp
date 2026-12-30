#include "cea/cea_pal.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

extern "C" {

void cea_pal_get_os_info(CeaOsInfo* out_info) {
    if (out_info == 0) {
        return;
    }
    memset(out_info, 0, sizeof(CeaOsInfo));
    out_info->platform = CEA_PLATFORM_HOST_TEST;
    out_info->major_version = 0;
    out_info->minor_version = 0;
    out_info->build_number = 0;
    out_info->has_aygshell = CEA_FALSE;
    strncpy(out_info->platform_name, "Host", sizeof(out_info->platform_name) - 1);
}

cea_u32 cea_pal_get_tick_ms(void) {
    clock_t c = clock();
    return (cea_u32)((c * 1000UL) / (CLOCKS_PER_SEC > 0 ? CLOCKS_PER_SEC : 1));
}

cea_bool cea_pal_has_aygshell(void) {
    return CEA_FALSE;
}

cea_bool cea_pal_get_exe_dir(char* out_path, size_t out_cap) {
    if (out_path == 0 || out_cap == 0) {
        return CEA_FALSE;
    }
    strncpy(out_path, ".", out_cap - 1);
    out_path[out_cap - 1] = '\0';
    return CEA_TRUE;
}

cea_bool cea_pal_get_config_dir(char* out_path, size_t out_cap) {
    if (out_path == 0 || out_cap == 0) {
        return CEA_FALSE;
    }
    strncpy(out_path, "config", out_cap - 1);
    out_path[out_cap - 1] = '\0';
    return CEA_TRUE;
}

} /* extern "C" */

namespace cea {

CeaWatchdogStore* cea_pal_create_watchdog_store() {
    return new MemoryWatchdogStore();
}

void cea_pal_destroy_watchdog_store(CeaWatchdogStore* store) {
    delete store;
}

} /* namespace cea */
