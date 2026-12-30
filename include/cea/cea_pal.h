#ifndef CEA_PAL_H
#define CEA_PAL_H

/*
 * Platform Abstraction Layer (PAL) for host tests and Windows CE / Mobile.
 */

#include "cea/cea_types.h"
#include "cea/cea_watchdog.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CeaOsInfo {
    CeaOsPlatform platform;
    cea_u32 major_version;
    cea_u32 minor_version;
    cea_u32 build_number;
    cea_bool has_aygshell;
    char platform_name[64];
} CeaOsInfo;

void cea_pal_get_os_info(CeaOsInfo* out_info);
cea_u32 cea_pal_get_tick_ms(void);
cea_bool cea_pal_has_aygshell(void);
cea_bool cea_pal_get_config_dir(char* out_path, size_t out_cap);
cea_bool cea_pal_get_exe_dir(char* out_path, size_t out_cap);

#ifdef __cplusplus
}

namespace cea {

CeaWatchdogStore* cea_pal_create_watchdog_store();
void cea_pal_destroy_watchdog_store(CeaWatchdogStore* store);

} /* namespace cea */

#endif /* __cplusplus */

#endif /* CEA_PAL_H */
