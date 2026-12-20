/* The library's side of game_library.h: takes the program's table and hands it to the
 * translated code under the names that code uses. */
#define RECOMP_REGS_BLOCK
#ifdef _WIN32
#define RECOMP_REGS ((struct RecompRegs *)0)
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif

#include "recomp_types.h"

#include "../game_library.h"
#include "library_info.h"

static GameHost host;

/* library.h declares these as constant. Nothing reads them before they are set here. */
uint32_t library_tls_index, library_tls_offset;
ptrdiff_t library_memory_offset;
uint32_t library_code_low, library_code_high;
volatile uint32_t *library_calls, *library_calls_next;
volatile uint64_t *library_calls_count;

/* The inline functions of recomp_types.h come before library.h gives these new names. */
ptrdiff_t g_xbox_mem_offset;
uint32_t g_xbox_code_lo, g_xbox_code_hi;

void *library_set_jump;

extern void xbe_entry_point(void);
extern const GameLibraryHook library_hooks[];

EXPORT const GameLibrary *game_library_open(const GameHost *program)
{
    static const GameLibrary library = {
        GAME_LIBRARY_INTERFACE, sizeof(RecompRegs), LIBRARY_XBE_SHA256, recomp_lookup,
        xbe_entry_point, library_hooks
    };

    if (program->interface_number != GAME_LIBRARY_INTERFACE || program->registers_size != sizeof(RecompRegs))
        return NULL;
    /* An assignment would call memcpy, which is in the table that is only being copied. */
    for (size_t i = 0; i < sizeof host; i++)
        ((volatile char *)&host)[i] = ((const char *)program)[i];
    library_tls_index = host.tls_index;
    library_tls_offset = host.tls_offset;
    library_memory_offset = g_xbox_mem_offset = host.memory_offset;
    library_code_low = g_xbox_code_lo = host.code_low;
    library_code_high = g_xbox_code_hi = host.code_high;
    library_calls = host.calls;
    library_calls_next = host.calls_next;
    library_calls_count = host.calls_count;
    library_set_jump = host.set_jump;
    return recomp_dispatch_init() ? &library : NULL;
}

/* Only kernel imports are answered by hand; hooks sit in the functions themselves. */
recomp_func_t recomp_lookup_manual(uint32_t va) { return va < 0xFE000000u ? NULL : host.lookup_import(va); }
recomp_func_t recomp_lookup_kernel(uint32_t va) { return host.lookup_kernel(va); }
void recomp_icall_fail_log(uint32_t va) { host.call_failed(va); }
void recomp_icall_not_code_log(uint32_t va) { host.call_not_code(va); }
void recomp_unimpl(const char *text, uint32_t va) { host.untranslated(text, va); }
void library_unresolved(uint32_t va) { host.unresolved(va); }
void recomp_debug_service(uint32_t service, uint32_t argument) { host.debug_service(service, argument); }
void xbox_Cpuid(uint32_t leaf, uint32_t subleaf, uint32_t out[4]) { host.cpuid(leaf, subleaf, out); }
uint64_t xbox_ReadTimeStampCounter(void) { return host.time_stamp(); }
uint32_t xbox_PortIn(uint32_t port, int width) { return host.port_in(port, width); }
void xbox_PortOut(uint32_t port, uint32_t value, int width) { host.port_out(port, value, width); }
jmp_buf *recomp_setjmp_slot(uint32_t va) { return host.jump_slot(va); }
int recomp_guest_longjmp(uint32_t va, uint32_t value) { return host.jump_back(va, value); }

#undef memcpy
#undef memmove
#undef memset
#undef memcmp
void *calloc(size_t count, size_t size) { return host.calloc(count, size); }
/* The compiler calls these on its own for larger copies. */
void *memcpy(void *to, const void *from, size_t size) { return host.memcpy(to, from, size); }
void *memmove(void *to, const void *from, size_t size) { return host.memmove(to, from, size); }
void *memset(void *to, int value, size_t size) { return host.memset(to, value, size); }
int memcmp(const void *a, const void *b, size_t size) { return host.memcmp(a, b, size); }

#define FORWARD(name) double name(double x) { return host.name(x); }
FORWARD(sin) FORWARD(cos) FORWARD(tan) FORWARD(log2) FORWARD(log1p) FORWARD(exp2) FORWARD(expm1)
FORWARD(floor) FORWARD(ceil) FORWARD(trunc) FORWARD(rint) FORWARD(nearbyint)
double atan2(double y, double x) { return host.atan2(y, x); }
double fmod(double x, double y) { return host.fmod(x, y); }
double remquo(double x, double y, int *quotient) { return host.remquo(x, y, quotient); }
double frexp(double x, int *exponent) { return host.frexp(x, exponent); }
double ldexp(double x, int exponent) { return host.ldexp(x, exponent); }
double scalbn(double x, int exponent) { return host.scalbn(x, exponent); }

/* A plain function would leave the frame that setjmp has to come back to. */
#if defined(_WIN32)
__asm__(".globl library_setjmp\nlibrary_setjmp:\n"
        "\txorl %edx, %edx\n\tjmpq *library_set_jump(%rip)\n");

/* Touches a large frame page by page, as the compiler expects of this name. */
__asm__(".globl ___chkstk_ms\n___chkstk_ms:\n"
        "\tpushq %rcx\n\tpushq %rax\n\tleaq 24(%rsp), %rcx\n"
        "1:\tcmpq $0x1000, %rax\n\tjb 2f\n\tsubq $0x1000, %rcx\n\torq $0, (%rcx)\n\tsubq $0x1000, %rax\n\tjmp 1b\n"
        "2:\tsubq %rax, %rcx\n\torq $0, (%rcx)\n\tpopq %rax\n\tpopq %rcx\n\tretq\n");

int DllMainCRTStartup(void *module, uint32_t reason, void *reserved)
{
    (void)module, (void)reason, (void)reserved;
    return 1;
}
#elif defined(__APPLE__) && defined(__aarch64__)
__asm__(".globl _library_setjmp\n.p2align 2\n_library_setjmp:\n"
        "\tadrp x16, _library_set_jump@PAGE\n\tldr x16, [x16, _library_set_jump@PAGEOFF]\n\tbr x16\n");
#elif defined(__APPLE__)
__asm__(".globl _library_setjmp\n_library_setjmp:\n\tjmpq *_library_set_jump(%rip)\n");
#elif defined(__aarch64__)
__asm__(".globl library_setjmp\n.hidden library_setjmp\nlibrary_setjmp:\n"
        "\tadrp x16, library_set_jump\n\tldr x16, [x16, :lo12:library_set_jump]\n\tbr x16\n");
#else
__asm__(".globl library_setjmp\n.hidden library_setjmp\nlibrary_setjmp:\n"
        "\tjmpq *library_set_jump(%rip)\n");
#endif
