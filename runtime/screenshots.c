#include "screenshots.h"

#include <stdio.h>

#include "video/video_player.h"

#ifdef _WIN32

#include <windows.h>

#include <xbox/xboxrecomp.h>

#include "nv2a_mmio_hook.h"

/* One line on the film overlay: what the game set and how bright its picture is. */
static void log_overlay(int number)
{
    uint32_t regs[0x1000 / 4];

    if (!nv2a_hook_pvideo_snapshot(regs))
        return;
    for (int bank = 0; bank < 2; bank++) {
        uint32_t at = regs[(NV_PVIDEO_BASE + 4 * bank) / 4] + regs[(NV_PVIDEO_OFFSET + 4 * bank) / 4];
        uint32_t size = regs[(NV_PVIDEO_SIZE_IN + 4 * bank) / 4];
        uint32_t format = regs[(NV_PVIDEO_FORMAT + 4 * bank) / 4];
        uint32_t bytes = (format & NV_PVIDEO_FORMAT_PITCH) * (size >> 16 & 0x7FF);
        uint64_t sum = 0;

        if (!bytes || at + (uint64_t)bytes > 0x04000000)
            continue;
        const uint8_t *picture = (const uint8_t *)xbox_GetMemoryOffset() + 0x80000000u + at;
        for (uint32_t i = 0; i < bytes; i += 2)
            sum += picture[i];
        fprintf(stderr, "[OVERLAY] shot %d bank %d: buffer %08X stop %08X at %08X size %08X "
                        "format %08X limit %08X key %08X, mean luma %u\n",
                number, bank, regs[NV_PVIDEO_BUFFER / 4], regs[NV_PVIDEO_STOP / 4], at, size,
                format, regs[(NV_PVIDEO_LIMIT + 4 * bank) / 4], regs[NV_PVIDEO_COLOR_KEY / 4],
                (unsigned)(sum / (bytes / 2)));
    }
}

static DWORD WINAPI shot_loop(void *dir)
{
    char path[1200];

    for (int number = 1;;) {
        Sleep(1000);
        snprintf(path, sizeof path, "%s/shot-%04d.bmp", (const char *)dir, number);
        if (xbox_FramebufferDumpBmp(path) != 0)
            continue;
        log_overlay(number++);
    }
}

void screenshots_start(const char *dir)
{
    HANDLE thread = CreateThread(NULL, 0, shot_loop, (void *)dir, 0, NULL);
    if (thread)
        CloseHandle(thread);
}

#else

void screenshots_start(const char *dir)
{
    (void)dir;
    fprintf(stderr, "--shots works on Windows only\n");
}

#endif
