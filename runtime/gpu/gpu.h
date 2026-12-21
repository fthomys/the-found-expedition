#ifndef FE_GPU_H
#define FE_GPU_H

/* The renderer: takes what the game sends to the NV2A and draws it with SDL's
 * GPU interface (Direct3D 12, Vulkan or Metal). */

#include <stdint.h>

typedef struct SDL_GPUDevice SDL_GPUDevice;
typedef struct SDL_GPUTexture SDL_GPUTexture;

/* Call on the main thread after SDL_Init and before the game starts. `driver`
 * is "vulkan", "direct3d12", "metal" or NULL. 0 when there is no usable
 * graphics card. */
int gpu_start(const char *driver);
/* Whether the game can be drawn with it on this computer. */
int gpu_works(const char *driver);
SDL_GPUDevice *gpu_device(void);
/* Begins to make the shaders that earlier starts needed, and to read the names of
 * the disc's textures in `game_folder`, then the packs in the player's folder.
 * `names_read` runs on a thread of its own once the names are there (may be NULL). */
void gpu_prepare(const char *user_folder, const char *game_folder, void (*names_read)(void));

/* How pictures are drawn. The first time before the game starts, then whenever
 * it should change, which the next frame does. */
typedef struct {
    int scale;                  /* this many times larger than on the Xbox */
    int samples;                /* per pixel, for smooth edges: 1, 2, 4 or 8 */
    int anisotropy;             /* 1 to 16, for sharp textures at an angle */
    float squeeze;              /* the width of what is made for 4:3 over the screen's */
    int texture_packs;          /* whose pictures are drawn, as in texture_packs_set() */
    int write_textures;         /* the game's textures as PNG files in the player's folder */
    int sharpen, bloom, colors; /* effects on the world, each 0 (off) to 2 */
} GpuPicture;

void gpu_set_picture(const GpuPicture *picture);

/* Writes the next finished frame to a BMP file. */
void gpu_screenshot(const char *path);

typedef struct {
    SDL_GPUTexture *texture;
    uint32_t width, height;
    uint32_t levels;            /* each half as large as the one before */
} GpuFrame;

/* The newest finished frame for the window's thread, which may read it until
 * the next call. 0 when nothing new came since. */
int gpu_take_frame(GpuFrame *frame);
/* Called on the renderer's thread when there is a new one. */
void gpu_on_frame(void (*function)(void));

#endif
