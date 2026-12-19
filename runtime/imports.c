#include "imports.h"

recomp_func_t imports_lookup(uint32_t va)
{
    switch (va) {
    case IMPORT_AV_SEND_TV_ENCODER_OPTION: return on_av_send_tv_encoder_option;
    case IMPORT_EX_QUERY_NON_VOLATILE_SETTING: return on_ex_query_non_volatile_setting;
    case IMPORT_PS_CREATE_SYSTEM_THREAD_EX: return on_ps_create_system_thread_ex;
    case THREAD_START: return on_thread_start;
    default: return NULL;
    }
}
