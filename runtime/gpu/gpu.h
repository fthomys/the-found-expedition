#ifndef FE_GPU_H
#define FE_GPU_H

/* The renderer: takes what the game sends to the NV2A and draws it with SDL's
 * GPU interface (Direct3D 12, Vulkan or Metal). */

#include <stdint.h>

typedef struct SDL_GPUDevice SDL_GPUDevice;
typedef struct SDL_GPUTexture SDL_GPUTexture;

typedef struct {
    int scale;                  /* pictures are drawn this many times larger */
    int samples;                /* per pixel, for smooth edges: 1, 2, 4 or 8 */
    int anisotropy;             /* 1 to 16, for sharp textures at an angle */
    const char *driver;         /* "vulkan", "direct3d12", "metal" or NULL */
} GpuOptions;

/* Call on the main thread after SDL_Init and before the game starts. 0 when
 * there is no usable graphics card. */
int gpu_start(const GpuOptions *options);
SDL_GPUDevice *gpu_device(void);

/* Writes the next finished frame to a BMP file. */
void gpu_screenshot(const char *path);

typedef struct {
    SDL_GPUTexture *texture;
    uint32_t width, height;
} GpuFrame;

/* The newest finished frame for the window's thread, which may read it until
 * the next call. 0 when nothing new came since. */
int gpu_take_frame(GpuFrame *frame);
/* Called on the renderer's thread when there is a new one. */
void gpu_on_frame(void (*function)(void));

#endif
