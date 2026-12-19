#include "crash.h"

#include <stdio.h>
#include <stdlib.h>

#include <xbox/xboxrecomp.h>

extern RECOMP_TLS uint32_t g_eax, g_ecx, g_edx, g_esp;
extern RECOMP_TLS uint32_t g_ebx, g_esi, g_edi;
extern ptrdiff_t g_xbox_mem_offset;
extern volatile uint32_t g_icall_trace[16];
extern volatile uint32_t g_icall_trace_idx;

void crash_print_guest_state(void)
{
    fprintf(stderr, "  eax=%08X ecx=%08X edx=%08X ebx=%08X esi=%08X edi=%08X esp=%08X\n",
            g_eax, g_ecx, g_edx, g_ebx, g_esi, g_edi, g_esp);
    if (!g_xbox_mem_offset || !g_esp)
        return;

    /* Guest frames have no reliable ebp chain, so this scans for values that
     * lie in code. Stale addresses of calls that already returned show up too. */
    const uint32_t *stack = (const uint32_t *)((uintptr_t)g_xbox_mem_offset + g_esp);
    int shown = 0;
    fprintf(stderr, "  guest return addresses, innermost first:\n");
    for (int i = 0; i < 256 && shown < 24; i++) {
        if (stack[i] > g_xbox_code_lo && stack[i] < g_xbox_code_hi) {
            fprintf(stderr, "    [esp+%-4d] %08X\n", i * 4, stack[i]);
            shown++;
        }
    }
    fprintf(stderr, "  last indirect calls:");
    for (uint32_t i = 0; i < 16; i++)
        fprintf(stderr, " %08X", g_icall_trace[(g_icall_trace_idx + i) & 15]);
    fprintf(stderr, "\n");
}

#ifdef _WIN32

#include <windows.h>
#include <dbghelp.h>

#include "nv2a_mmio_hook.h"

#define NV2A 0xFD000000u
#define NV2A_PVIDEO (NV2A + 0x8000u)

static LONG CALLBACK on_exception(PEXCEPTION_POINTERS info)
{
    const EXCEPTION_RECORD *record = info->ExceptionRecord;
    union {
        SYMBOL_INFO info;
        char bytes[sizeof(SYMBOL_INFO) + 256];
    } symbol = {0};
    DWORD64 offset = 0;

    if (record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION)
        return EXCEPTION_CONTINUE_SEARCH;
    if (xbox_VehMmioFault(info))
        return EXCEPTION_CONTINUE_EXECUTION;

    uintptr_t fault = record->ExceptionInformation[1];
    uintptr_t guest = fault - (uintptr_t)g_xbox_mem_offset;
    if (guest - NV2A_PVIDEO < 0x1000 &&
        nv2a_hook_handle_mmio(info->ContextRecord, fault, (uint32_t)guest,
                              record->ExceptionInformation[0] == 1))
        return EXCEPTION_CONTINUE_EXECUTION;
    /* Other GPU registers: the toolkit's own handler comes after this one. */
    if (guest - NV2A < 0x01000000u)
        return EXCEPTION_CONTINUE_SEARCH;

    fprintf(stderr, "[CRASH] %s of guest address %08llX (host %p)\n",
            record->ExceptionInformation[0] ? "write" : "read",
            (unsigned long long)(fault - (uintptr_t)g_xbox_mem_offset), (void *)fault);
    symbol.info.SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol.info.MaxNameLen = 255;
    if (SymFromAddr(GetCurrentProcess(), info->ContextRecord->Rip, &offset, &symbol.info))
        fprintf(stderr, "  in %s+0x%llX\n", symbol.info.Name, (unsigned long long)offset);
    crash_print_guest_state();
    return EXCEPTION_CONTINUE_SEARCH;
}

void crash_handler_install(void)
{
    /* Symbols are loaded now because a faulting process may not be able to. */
    SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME);
    SymInitialize(GetCurrentProcess(), NULL, TRUE);
    AddVectoredExceptionHandler(1, on_exception);
    /* A crash ends the process with its exit code instead of a dialog. */
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
}

#else

#include <signal.h>
#include <string.h>

static void on_signal(int signal_number, siginfo_t *info, void *context)
{
    if (xbox_PosixMmioFault(context, (uintptr_t)info->si_addr))
        return;
    fprintf(stderr, "[CRASH] signal %d at guest address %08llX\n", signal_number,
            (unsigned long long)((uintptr_t)info->si_addr - (uintptr_t)g_xbox_mem_offset));
    crash_print_guest_state();
    signal(signal_number, SIG_DFL);
}

void crash_handler_install(void)
{
    struct sigaction action;

    memset(&action, 0, sizeof action);
    action.sa_sigaction = on_signal;
    action.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &action, NULL);
    /* macOS reports a protected page as SIGBUS. */
    sigaction(SIGBUS, &action, NULL);
}

#endif
