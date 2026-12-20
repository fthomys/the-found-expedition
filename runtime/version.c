#include "version.h"

#include <string.h>

#include <SDL3/SDL.h>

#include "version_info.h"

#if defined(__x86_64__) || defined(_M_X64)
#define ARCH "x86_64"
#elif defined(__aarch64__) || defined(_M_ARM64)
#define ARCH "arm64"
#else
#define ARCH "unknown"
#endif

const char version_project[] = "The Found Expedition Recompilation Project";

static const char *disc_name(void)
{
    if (!strcmp(FE_VERSION, "germany"))
        return "Germany";
    if (!strcmp(FE_VERSION, "europe"))
        return "Europe";
    if (!strcmp(FE_VERSION, "usa"))
        return "USA";
    return FE_VERSION;
}

static const char *renderer_name(const char *driver)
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

void version_build_line(const char *renderer, char *out, size_t size)
{
    const char *shown = renderer_name(renderer);

    SDL_snprintf(out, size, "%s %s - %s%s%s - Build: %s - %s UTC", SDL_GetPlatform(), ARCH,
                 disc_name(), shown ? " - " : "", shown ? shown : "", FE_SHOWN, FE_BUILT);
}
