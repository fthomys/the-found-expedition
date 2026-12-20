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
/* Begins to make the shaders that earlier starts needed. `folder` is the player's. */
void gpu_prepare(const char *folder);

/* How pictures are drawn. The first time before the game starts, then whenever
 * it should change, which the next frame does. */
typedef struct {
    int scale;                  /* this many times larger than on the Xbox */
    int samples;                /* per pixel, for smooth edges: 1, 2, 4 or 8 */
    int anisotropy;             /* 1 to 16, for sharp textures at an angle */
    float squeeze;              /* the width of what is made for 4:3 over the screen's */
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
