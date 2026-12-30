#ifndef CEA_WINCE_PSL_H
#define CEA_WINCE_PSL_H

/*
 * Clean-room WinCE 4.2 / 5.x Protected Server Library (PSL) dispatch table
 * patcher. Explicitly disabled on WinCE 6.0+ where kernel/user boundaries
 * prevent direct UserKInfo patching from user-mode DLLs.
 */

#include "cea/cea_types.h"

/* Standard WinCE API set indices (sysintr / kfuncs) */
#define CEA_SH_WIN32 0U
#define CEA_SH_GDI   16U
#define CEA_SH_WMGR  17U

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CeaPslHookEntry {
    cea_u32 api_set;        /* CEA_SH_GDI or CEA_SH_WMGR */
    cea_u32 method_index;   /* index into CINFO.ppfnMethods */
    void*   hook_fn;        /* replacement function pointer */
    void**  orig_fn_out;    /* receives original function pointer */
    cea_bool installed;     /* CEA_TRUE if currently patched */
} CeaPslHookEntry;

cea_bool cea_psl_is_supported(void);
cea_bool cea_psl_install_hooks(CeaPslHookEntry* table, size_t count);
void     cea_psl_remove_hooks(CeaPslHookEntry* table, size_t count);

#ifdef __cplusplus
}
#endif

#endif /* CEA_WINCE_PSL_H */
