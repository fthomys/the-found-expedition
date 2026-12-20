#include "crash.h"

#include <stdio.h>
#include <stdlib.h>

#include <xbox/xboxrecomp.h>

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

static void print_host_stack(CONTEXT context)
{
    HANDLE process = GetCurrentProcess();
    union {
        SYMBOL_INFO info;
        char bytes[sizeof(SYMBOL_INFO) + 256];
    } symbol = {0};
    STACKFRAME64 frame = {
        .AddrPC = { .Offset = context.Rip, .Mode = AddrModeFlat },
        .AddrFrame = { .Offset = context.Rbp, .Mode = AddrModeFlat },
        .AddrStack = { .Offset = context.Rsp, .Mode = AddrModeFlat }
    };
    DWORD64 offset;

    /* After a call to nowhere the caller is all there is to find. */
    if (!context.Rip) {
        context.Rip = frame.AddrPC.Offset = *(const DWORD64 *)context.Rsp;
        context.Rsp += 8;
        frame.AddrStack.Offset = context.Rsp;
    }
    symbol.info.SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol.info.MaxNameLen = 255;
    for (int i = 0; i < 16; i++) {
        if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context,
                         NULL, SymFunctionTableAccess64, SymGetModuleBase64, NULL)
            || !frame.AddrPC.Offset)
            break;
        if (SymFromAddr(process, frame.AddrPC.Offset, &offset, &symbol.info))
            fprintf(stderr, "  %s %s+0x%llX\n", i ? "from" : "in", symbol.info.Name,
                    (unsigned long long)offset);
        else
            fprintf(stderr, "  %s %p\n", i ? "from" : "in", (void *)frame.AddrPC.Offset);
    }
}

void crash_print_calls(void)
{
    CONTEXT context;

    RtlCaptureContext(&context);
    print_host_stack(context);
}

static LONG CALLBACK on_exception(PEXCEPTION_POINTERS info)
{
    const EXCEPTION_RECORD *record = info->ExceptionRecord;

    if (record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION)
        return EXCEPTION_CONTINUE_SEARCH;
    if (xbox_VehMmioFault(info))
        return EXCEPTION_CONTINUE_EXECUTION;

    uintptr_t fault = record->ExceptionInformation[1];
    /* GPU registers: the toolkit's own handler comes after this one. */
    if (fault - (uintptr_t)g_xbox_mem_offset - 0xFD000000u < 0x01000000u)
        return EXCEPTION_CONTINUE_SEARCH;

    fprintf(stderr, "[CRASH] %s of guest address %08llX (host %p)\n",
            record->ExceptionInformation[0] == 8 ? "call" : record->ExceptionInformation[0] ? "write" : "read",
            (unsigned long long)(fault - (uintptr_t)g_xbox_mem_offset), (void *)fault);
    print_host_stack(*info->ContextRecord);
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

void crash_print_calls(void)
{
    crash_print_guest_state();
}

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
