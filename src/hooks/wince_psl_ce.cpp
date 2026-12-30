#if defined(_WIN32_WCE)

#include "wince_psl.h"
#include <windows.h>

/*
 * On ARM Windows CE 4.2 / 5.x, PUserKData is mapped read-only at 0xFFFFC800
 * and UserKInfo[KINX_APISETS] (index 24) lives at 0xFFFFCB60.
 * Accessing the dispatch table requires SetKMode(TRUE) + full permissions.
 */
#define CEA_ARM_APISETS_ADDR 0xFFFFCB60UL

typedef struct CeaCinfoCe5 {
    char     acName[4];
    cea_u8   disp_type;
    cea_u8   api_set;
    cea_u16  num_methods;
    void**   ppfn_methods;
} CeaCinfoCe5;

extern "C" {
    BOOL  SetKMode(BOOL fMode);
    DWORD SetProcPermissions(DWORD newperms);
}

static void** ResolveMethodSlot(cea_u32 api_set, cea_u32 method_index) {
    CeaCinfoCe5*** pp_sets = (CeaCinfoCe5***)CEA_ARM_APISETS_ADDR;
    CeaCinfoCe5** sets = *pp_sets;
    CeaCinfoCe5* info;
    if (sets == 0 || api_set >= 32U) {
        return 0;
    }
    info = sets[api_set];
    if (info == 0 || info->ppfn_methods == 0) {
        return 0;
    }
    if (method_index >= (cea_u32)info->num_methods) {
        return 0;
    }
    return &info->ppfn_methods[method_index];
}

extern "C" {

cea_bool cea_psl_is_supported(void) {
    OSVERSIONINFOW vi;
    memset(&vi, 0, sizeof(vi));
    vi.dwOSVersionInfoSize = sizeof(vi);
    if (!GetVersionExW(&vi)) {
        return CEA_FALSE;
    }
    /* Direct UserKInfo patching is only valid on WinCE 4.x / 5.x */
    return (vi.dwMajorVersion == 4U || vi.dwMajorVersion == 5U) ? CEA_TRUE : CEA_FALSE;
}

cea_bool cea_psl_install_hooks(CeaPslHookEntry* table, size_t count) {
    BOOL prev_kmode;
    DWORD prev_perms;
    size_t i;
    cea_bool any_installed = CEA_FALSE;

    if (table == 0 || count == 0 || !cea_psl_is_supported()) {
        return CEA_FALSE;
    }

    prev_kmode = SetKMode(TRUE);
    prev_perms = SetProcPermissions(0xFFFFFFFFUL);

    for (i = 0; i < count; ++i) {
        void** slot;
        if (table[i].hook_fn == 0 || table[i].orig_fn_out == 0) {
            continue;
        }
        slot = ResolveMethodSlot(table[i].api_set, table[i].method_index);
        if (slot == 0) {
            continue;
        }
        if (!table[i].installed) {
            *table[i].orig_fn_out = *slot;
            *slot = table[i].hook_fn;
            table[i].installed = CEA_TRUE;
            any_installed = CEA_TRUE;
        }
    }

    SetProcPermissions(prev_perms);
    SetKMode(prev_kmode);
    return any_installed;
}

void cea_psl_remove_hooks(CeaPslHookEntry* table, size_t count) {
    BOOL prev_kmode;
    DWORD prev_perms;
    size_t i;

    if (table == 0 || count == 0 || !cea_psl_is_supported()) {
        return;
    }

    prev_kmode = SetKMode(TRUE);
    prev_perms = SetProcPermissions(0xFFFFFFFFUL);

    for (i = 0; i < count; ++i) {
        void** slot;
        if (!table[i].installed || table[i].orig_fn_out == 0 || *table[i].orig_fn_out == 0) {
            continue;
        }
        slot = ResolveMethodSlot(table[i].api_set, table[i].method_index);
        if (slot != 0) {
            *slot = *table[i].orig_fn_out;
        }
        table[i].installed = CEA_FALSE;
    }

    SetProcPermissions(prev_perms);
    SetKMode(prev_kmode);
}

} /* extern "C" */

#endif /* _WIN32_WCE */
