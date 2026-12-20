#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include <SDL3/SDL.h>
#include <xbox/xboxrecomp.h>

#include "crash.h"
#include "disc.h"
#include "gpu/gpu.h"
#include "library_host.h"
#include "ohci.h"
#include "options.h"
#include "screenshots.h"
#include "settings.h"
#include "sha256.h"
#include "threads.h"
#include "version.h"
#include "video/video_player.h"
#include "window.h"

extern ptrdiff_t g_xbox_mem_offset;

typedef struct MCPXAPUState MCPXAPUState;
extern MCPXAPUState *mcpx_apu_init_standalone(uint8_t *ram);
extern MCPXAPUState *g_apu_state;

static Options options;
/* default.xbe of the disc that is played. */
static void *xbe;
static size_t xbe_size;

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

/* Reads the disc in `folder` and finds out which one it is. */
static int open_disc(const char *folder)
{
    char path[1100], digest[65];

    snprintf(path, sizeof path, "%s/default.xbe", folder);
    xbe = read_file(path, &xbe_size);
    if (!xbe)
        return 0;
    sha256_hex(xbe, xbe_size, digest);
    disc = disc_by_sha256(digest);
    if (!disc)
        fprintf(stderr, "%s is of no disc this program knows (sha256 %s).\n", path, digest);
    return disc != NULL;
}

static int find_disc(void)
{
    if (options.game_dir[0]) {
        if (open_disc(options.game_dir))
            return 1;
        if (!xbe)
            fprintf(stderr, "Cannot read default.xbe in %s.\n", options.game_dir);
        return 0;
    }
    for (int i = 0; i < 3; i++) {
        snprintf(options.game_dir, sizeof options.game_dir, "orig/%s", discs[i]->name);
        if (open_disc(options.game_dir))
            return 1;
    }
    options.game_dir[0] = 0;
    return 0;
}

static int boot(void)
{
    char build[160];

    if (!xbox_MemoryLayoutInit(xbe, xbe_size)) {
        fprintf(stderr, "Cannot map the Xbox address space.\n");
        free(xbe);
        return 1;
    }
    g_xbox_mem_offset = xbox_GetMemoryOffset();
    if (!library_start())
        return 1;

    g_apu_state = mcpx_apu_init_standalone((uint8_t *)xbox_GetMemoryBase());
    if (!g_apu_state)
        fprintf(stderr, "[BOOT] no APU, the game will run without sound\n");

    xbox_kernel_init();
    xbox_path_init(options.game_dir, options.user_dir);
    xbox_kernel_bridge_init();
    xbox_OhciInit();
    g_esp = XBOX_STACK_TOP;

    xbox_WatchdogStart();

    version_build_line(NULL, build, sizeof build);
    fprintf(stderr, "[BOOT] %s, %s\n", version_project, build);
    fprintf(stderr, "[BOOT] %s version, game %s, saves %s\n",
            disc->name, options.game_dir, options.user_dir);
    library_run();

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

int main(int argc, char **argv)
{
    int status = options_parse(&options, argc, argv);

    if (status >= 0)
        return status;
    if (!find_disc())
        return options.game_dir[0] ? 1 : without_game();
    options_use_disc(&options);
    if (!library_load(options.library))
        return 1;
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
