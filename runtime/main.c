#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include <SDL3/SDL.h>
#include <xbox/xboxrecomp.h>

#include "crash.h"
#include "gpu/gpu.h"
#include "ohci.h"
#include "options.h"
#include "screenshots.h"
#include "settings.h"
#include "sha256.h"
#include "threads.h"
#include "version.h"
#include "video/video_player.h"
#include "window.h"

/* Thread-local in the runtime: a plain extern would write a copy the guest never reads. */
extern RECOMP_TLS uint32_t g_esp;
extern ptrdiff_t g_xbox_mem_offset;

typedef struct MCPXAPUState MCPXAPUState;
extern MCPXAPUState *mcpx_apu_init_standalone(uint8_t *ram);
extern MCPXAPUState *g_apu_state;

extern int recomp_dispatch_init(void);
extern void xbe_entry_point(void);

static Options options;

static void *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    void *data = NULL;
    long length;

    if (!f)
        return NULL;
    if (!fseek(f, 0, SEEK_END) && (length = ftell(f)) > 0 && !fseek(f, 0, SEEK_SET)) {
        data = malloc((size_t)length);
        if (data && fread(data, 1, (size_t)length, f) != (size_t)length) {
            free(data);
            data = NULL;
        }
        *size = (size_t)length;
    }
    fclose(f);
    return data;
}

static void *load_xbe(size_t *size)
{
    char path[1024];
    char digest[65];
    void *xbe;

    snprintf(path, sizeof path, "%s/default.xbe", options.game_dir);
    xbe = read_file(path, size);
    if (!xbe) {
        fprintf(stderr, "Cannot read %s. Unpack your disc with tools/recompile.py "
                        "or name its folder with --game.\n", path);
        return NULL;
    }
    sha256_hex(xbe, *size, digest);
    if (strcmp(digest, FE_XBE_SHA256) != 0) {
        fprintf(stderr, "%s is not the %s version this program was built from.\n"
                        "  expected %s\n  found    %s\n",
                path, FE_VERSION, FE_XBE_SHA256, digest);
        free(xbe);
        return NULL;
    }
    return xbe;
}

static int boot(void)
{
    char build[160];
    size_t xbe_size = 0;
    void *xbe = load_xbe(&xbe_size);

    if (!xbe)
        return 1;
    if (!xbox_MemoryLayoutInit(xbe, xbe_size)) {
        fprintf(stderr, "Cannot map the Xbox address space.\n");
        free(xbe);
        return 1;
    }
    g_xbox_mem_offset = xbox_GetMemoryOffset();

    g_apu_state = mcpx_apu_init_standalone((uint8_t *)xbox_GetMemoryBase());
    if (!g_apu_state)
        fprintf(stderr, "[BOOT] no APU, the game will run without sound\n");

    xbox_kernel_init();
    xbox_path_init(options.game_dir, options.user_dir);
    xbox_kernel_bridge_init();
    xbox_OhciInit();
    g_esp = XBOX_STACK_TOP;

    if (!recomp_dispatch_init())
        fprintf(stderr, "[BOOT] flat dispatch table unavailable, indirect calls will be slow\n");
    xbox_WatchdogStart();

    version_build_line(NULL, build, sizeof build);
    fprintf(stderr, "[BOOT] %s, %s\n", version_project, build);
    fprintf(stderr, "[BOOT] %s version, game %s, saves %s\n",
            FE_VERSION, options.game_dir, options.user_dir);
    xbe_entry_point();

    fprintf(stderr, "[BOOT] the game returned\n");
    xbox_kernel_shutdown();
    xbox_MemoryLayoutShutdown();
    free(xbe);
    return 0;
}

static int start_gpu(void)
{
    /* Without a window nobody is playing: a test must not follow the controller
     * someone else plays with. */
    if (!options.headless && !SDL_Init(SDL_INIT_GAMEPAD))
        fprintf(stderr, "[BOOT] no controllers: %s\n", SDL_GetError());
    if (options.software)
        return 0;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "[BOOT] %s\n", SDL_GetError());
        return 0;
    }
    if (gpu_start(options.gpu[0] ? options.gpu : NULL))
        return 1;
    fprintf(stderr, "[BOOT] no usable graphics card, drawing on the CPU\n");
    return 0;
}

#ifdef FE_WITHOUT_GAME
/* What a package says until the launcher translates the player's disc: started from
 * its icon, a line on the terminal would never be seen. */
static int without_game(void)
{
    char build[160], text[640];

    version_build_line(NULL, build, sizeof build);
    SDL_snprintf(text, sizeof text,
                 "This early build holds no game.\n\n"
                 "The launcher that translates your own disc of Pitfall: The Lost Expedition "
                 "on this computer is still being built. Until then the game runs only from "
                 "a build of the source code:\nhttps://github.com/fthomys/the-found-expedition"
                 "\n\n%s", build);
    fprintf(stderr, "%s\n", text);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, version_project, text, NULL);
    return 0;
}
#endif

int main(int argc, char **argv)
{
    int status = options_parse(&options, argc, argv);

    if (status >= 0)
        return status;
#ifdef FE_WITHOUT_GAME
    return without_game();
#endif
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    crash_handler_install();
    settings_load(options.user_dir);
    if (options.dump_threads > 0)
        threads_dump_every(options.dump_threads);
    if (start_gpu()) {
        if (options.shots_dir[0])
            screenshots_start(options.shots_dir, gpu_screenshot);
        return window_run(boot, !options.headless);
    }
#ifdef _WIN32
    options_use_software();
    if (options.shots_dir[0])
        screenshots_start(options.shots_dir, NULL);
    return boot();
#else
    /* The toolkit's window for it is SDL2, which cannot be linked next to SDL3. */
    fprintf(stderr, "[BOOT] drawing on the CPU (--software) is only there on Windows so far\n");
    return 1;
#endif
}
