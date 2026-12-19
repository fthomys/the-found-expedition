#ifndef FOUND_EXPEDITION_IMPORTS_H
#define FOUND_EXPEDITION_IMPORTS_H

#include "recomp_types.h"

/* Kernel imports the runtime answers itself instead of the toolkit. All three
 * discs import the same functions in the same order, and the toolkit gives
 * import n the address 0xFE000000 + 4n. */
#define IMPORT(n) (0xFE000000u + 4 * (n))
#define IMPORT_NT_CREATE_FILE IMPORT(8)
#define IMPORT_EX_QUERY_NON_VOLATILE_SETTING IMPORT(50)
#define IMPORT_KE_BUG_CHECK IMPORT(116)
#define IMPORT_PS_CREATE_SYSTEM_THREAD_EX IMPORT(67)
#define IMPORT_AV_SEND_TV_ENCODER_OPTION IMPORT(146)

/* Above every import: where new threads start (guest_threads.c). */
#define THREAD_START 0xFE100000u

/* Argument n of a guest function at its entry. */
#define ARGUMENT(n) MEM32(g_esp + 4 + 4 * (n))

/* The handler for `va`, or NULL when the toolkit is to answer. */
recomp_func_t imports_lookup(uint32_t va);

void on_av_send_tv_encoder_option(void);
void on_ex_query_non_volatile_setting(void);
void on_ke_bug_check(void);
void on_nt_create_file(void);
void on_ps_create_system_thread_ex(void);
void on_thread_start(void);

#endif
