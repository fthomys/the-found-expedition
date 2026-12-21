#ifndef FE_GPU_TEXTURE_PACKS_H
#define FE_GPU_TEXTURE_PACKS_H

/* The game copies textures from textures.arc to memory unchanged, so their first level tells which one it
 * is. That way they can be written out as PNG, or drawn from a pack or as another texture of the disc. */

#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_gpu.h>

#include "textures.h"

enum { TEXTURE_UNKNOWN = -1, TEXTURE_ASK_AGAIN = -2 };

/* Reads the disc's names on a thread of its own, which then calls `names_read` (may be NULL),
 * the place for texture_add(). The packs are folders in "Texture packs" in the user folder. */
void texture_packs_start(SDL_GPUDevice *device, const char *game_folder, const char *user_folder,
                         void (*names_read)(void));
/* 0 draws no pack, TEXTURE_PACKS_ALL all of them with the first picture of a name, and a
 * folder's texture_pack_key() that one. Another choice reads the files again. */
enum { TEXTURE_PACKS_ALL = 1 };
int texture_pack_key(const char *folder);
void texture_packs_set(int pack, int write_out);
/* Once the names are read. */
int texture_packs_ready(void);

/* The key of a texture: its first level as in memory. */
uint64_t texture_key(const void *first_level, size_t bytes);
/* Its number, TEXTURE_UNKNOWN for one that is not on the disc, or
 * TEXTURE_ASK_AGAIN while the names are still being read. */
int texture_find(uint64_t key);
/* Once the names are read. */
int texture_named(const char *name);

/* What to draw in its place, NULL for the game's own picture. */
SDL_GPUTexture *texture_pack_picture(int number);
/* Shows texture `instead` in the place of `number`, -1 for its own again. */
void texture_show_instead(int number, int instead);
/* A picture of ours under a new name, 0xAARRGGBB with the rows from the top.
 * Its number, or -1. Only in `names_read`. */
int texture_add(const char *name, uint32_t width, uint32_t height, const uint32_t *pixels);
/* A disc texture as 0xAARRGGBB with the rows from the top, to make new ones
 * from. Free it. NULL when there is none. */
uint32_t *texture_disc_pixels(int number, uint32_t *width, uint32_t *height);

/* Calls `take` once for each texture of the disc with its file name in a pack. It may change the pixels,
 * 0xAARRGGBB from the top row, and 0 ends the walk. Returns the number of calls, -1 without a readable disc. */
typedef int (*TextureTake)(void *data, const char *file, uint32_t width, uint32_t height, uint32_t *pixels);
int texture_packs_each(const char *game_folder, TextureTake take, void *data, SDL_AtomicInt *done,
                       SDL_AtomicInt *total);
/* Whole or not at all, also when the program ends meanwhile. */
int texture_save_png(SDL_Surface *surface, const char *path);

/* Writes every texture of the disc where texture_write_out() puts them; files that are there stay.
 * `done` and `total` count the entries for another thread. Returns the number written, or -1 as above. */
int texture_packs_write_all(const char *game_folder, const char *user_folder, SDL_AtomicInt *done,
                            SDL_AtomicInt *total);

/* Writes the game's picture out once, when that is switched on. */
void texture_write_out(int number, const Texture *texture, const uint8_t *data,
                       const uint32_t *palette);

void texture_packs_next_frame(void);

#endif
