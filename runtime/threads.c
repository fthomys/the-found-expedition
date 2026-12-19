#include "threads.h"

#include <stdio.h>

#ifdef _WIN32

#include <windows.h>
#include <dbghelp.h>
#include <tlhelp32.h>

enum { MAX_FRAMES = 40 };

static void print_stack(DWORD id, HANDLE thread)
{
    HANDLE process = GetCurrentProcess();
    CONTEXT context = {0};
    STACKFRAME64 frame = {0};
    DWORD64 frames[MAX_FRAMES];
    int count = 0;

    context.ContextFlags = CONTEXT_FULL;
    /* Nothing between suspend and resume may take a lock the thread could hold. */
    if (SuspendThread(thread) == (DWORD)-1)
        return;
    if (GetThreadContext(thread, &context)) {
        frame.AddrPC.Offset = context.Rip;
        frame.AddrFrame.Offset = context.Rbp;
        frame.AddrStack.Offset = context.Rsp;
        frame.AddrPC.Mode = frame.AddrFrame.Mode = frame.AddrStack.Mode = AddrModeFlat;
        while (count < MAX_FRAMES &&
               StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, thread, &frame, &context, NULL,
                           SymFunctionTableAccess64, SymGetModuleBase64, NULL) &&
               frame.AddrPC.Offset)
            frames[count++] = frame.AddrPC.Offset;
    }
    ResumeThread(thread);

    fprintf(stderr, "[THREAD] %lu\n", id);
    for (int i = 0; i < count; i++) {
        union {
            SYMBOL_INFO info;
            char bytes[sizeof(SYMBOL_INFO) + 256];
        } symbol = {0};
        DWORD64 offset = 0;

        symbol.info.SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol.info.MaxNameLen = 255;
        if (SymFromAddr(process, frames[i], &offset, &symbol.info))
            fprintf(stderr, "  %s+0x%llX\n", symbol.info.Name, (unsigned long long)offset);
        else
            fprintf(stderr, "  %p\n", (void *)frames[i]);
    }
}

static DWORD WINAPI dump_loop(void *seconds)
{
    for (;;) {
        Sleep((DWORD)(uintptr_t)seconds * 1000);

        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        THREADENTRY32 entry = {sizeof entry};
        if (snapshot == INVALID_HANDLE_VALUE)
            continue;
        for (BOOL more = Thread32First(snapshot, &entry); more; more = Thread32Next(snapshot, &entry)) {
            if (entry.th32OwnerProcessID != GetCurrentProcessId() ||
                entry.th32ThreadID == GetCurrentThreadId())
                continue;
            HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT |
                                       THREAD_QUERY_INFORMATION, FALSE, entry.th32ThreadID);
            if (thread) {
                print_stack(entry.th32ThreadID, thread);
                CloseHandle(thread);
            }
        }
        CloseHandle(snapshot);
        fprintf(stderr, "[THREAD] end of dump\n");
    }
}

void threads_dump_every(int seconds)
{
    HANDLE thread = CreateThread(NULL, 0, dump_loop, (void *)(uintptr_t)seconds, 0, NULL);
    if (thread)
        CloseHandle(thread);
}

#else

void threads_dump_every(int seconds)
{
    (void)seconds;
    fprintf(stderr, "--dump-threads works on Windows only\n");
}

#endif
