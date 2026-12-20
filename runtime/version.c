#include "version.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "disc.h"
#include "version_info.h"

#if defined(__x86_64__) || defined(_M_X64)
#define ARCH "x86_64"
#elif defined(__aarch64__) || defined(_M_ARM64)
#define ARCH "arm64"
#else
#define ARCH "unknown"
#endif

const char version_project[] = "The Found Expedition Recompilation Project";

const char *version_renderer_name(const char *driver)
{
    if (!driver)
        return NULL;
    if (!strcmp(driver, "vulkan"))
        return "Vulkan";
    if (!strcmp(driver, "metal"))
        return "Metal";
    if (!strcmp(driver, "direct3d12"))
        return "Direct3D 12";
    return driver;
}

void version_credit_lines(const char *renderer, char *first, char *second, size_t size)
{
    const char *shown = version_renderer_name(renderer);
    int year = 0, month = 0, day = 0, hour = 0, minute = 0;

    sscanf(FE_BUILT, "%d-%d-%d %d:%d", &year, &month, &day, &hour, &minute);
    SDL_snprintf(first, size, "%s  |  Build %s", version_project, FE_SHOWN);
    SDL_snprintf(second, size, "%s%s%s  |  %s %s  |  %02d.%02d.%04d %02d:%02d UTC", disc->title,
                 shown ? "  |  " : "", shown ? shown : "", SDL_GetPlatform(), ARCH, day, month, year,
                 hour, minute);
}

void version_short_line(char *out, size_t size)
{
    SDL_snprintf(out, size, "%s, %s %s", FE_SHOWN, SDL_GetPlatform(), ARCH);
}

const char *version_revision(void)
{
    return FE_REVISION;
}

long long version_committed(void)
{
    return FE_COMMITTED;
}

void version_build_line(const char *renderer, char *out, size_t size)
{
    const char *shown = version_renderer_name(renderer);

    SDL_snprintf(out, size, "%s %s%s%s%s%s - Build: %s - %s UTC", SDL_GetPlatform(), ARCH,
                 disc ? " - " : "", disc ? disc->title : "", shown ? " - " : "", shown ? shown : "", FE_SHOWN, FE_BUILT);
}
