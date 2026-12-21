#include "imports.h"

#include <stdio.h>

#include "crash.h"

/* Halts a console. The game's exit() and abort() end here. */
static void on_ke_bug_check(void)
{
    fprintf(stderr, "[CRASH] the game stopped itself, code %08X\n", ARGUMENT(0));
    crash_print_calls();
    recomp_lookup_kernel(IMPORT_KE_BUG_CHECK)();
}

recomp_func_t imports_lookup(uint32_t va)
{
    switch (va) {
    case IMPORT_AV_SEND_TV_ENCODER_OPTION: return on_av_send_tv_encoder_option;
    case IMPORT_EX_QUERY_NON_VOLATILE_SETTING: return on_ex_query_non_volatile_setting;
    case IMPORT_KE_BUG_CHECK: return on_ke_bug_check;
    case IMPORT_NT_CREATE_FILE: return on_nt_create_file;
    case IMPORT_PS_CREATE_SYSTEM_THREAD_EX: return on_ps_create_system_thread_ex;
    case THREAD_START: return on_thread_start;
    default: return NULL;
    }
}
