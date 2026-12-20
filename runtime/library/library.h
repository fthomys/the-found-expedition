/* Comes before every file of translated code in a game library. The library uses no C
 * library and no headers of the system, so a player needs nothing but the compiler. */
#ifndef FOUND_EXPEDITION_LIBRARY_H
#define FOUND_EXPEDITION_LIBRARY_H

#define RECOMP_GENERATED_CODE
#define RECOMP_REGS_BLOCK

#include <stddef.h>
#include <stdint.h>

#define LOCAL __attribute__((visibility("hidden")))

#ifdef _WIN32
/* Constant for the compiler, so that it looks the block up once per function. */
extern const uint32_t library_tls_index LOCAL, library_tls_offset LOCAL;
struct RecompRegs;

/* A library cannot name a thread-local variable of the program on Windows. */
static inline __attribute__((always_inline)) struct RecompRegs *library_registers(void)
{
    char *block;

    __asm__("movq %%gs:0x58, %0\n\tmovq (%0,%1,8), %0"
            : "=&r"(block) : "r"((uint64_t)library_tls_index));
    return (struct RecompRegs *)(block + library_tls_offset);
}
#define RECOMP_REGS library_registers()
#endif

#include "recomp_types.h"

extern const ptrdiff_t library_memory_offset LOCAL;
extern const uint32_t library_code_low LOCAL, library_code_high LOCAL;
extern volatile uint32_t *const library_calls LOCAL, *const library_calls_next LOCAL;
extern volatile uint64_t *const library_calls_count LOCAL;

#define g_xbox_mem_offset library_memory_offset
#define g_xbox_code_lo library_code_low
#define g_xbox_code_hi library_code_high
#define g_icall_trace library_calls
#define g_icall_trace_idx (*library_calls_next)
#define g_icall_count (*library_calls_count)

#endif
