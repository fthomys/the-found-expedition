#ifndef FOUND_EXPEDITION_SCENE_H
#define FOUND_EXPEDITION_SCENE_H

#include <stdbool.h>

#include <SDL3/SDL.h>

#include "table_places.h"

/* The table behind everything. The graphics card adds up its light in every frame; without one it is
 * put together once, and again when something on it changes. */
#define STAGE_W 1920
#define STAGE_H 1080

typedef struct {
    float time;         /* in seconds */
    float lamp;         /* 0 is out */
    float dim;          /* 1 behind a page */
    float way;          /* how much of the way on the map is red */
    float x, y;         /* the pointer, on the stage */
    float sway;         /* how much the table shifts with it, 0 to 1 */
    TableThing thing;   /* the one that is pointed at */
    float glow;         /* how much it is lit up */
} SceneState;

/* `device` is the renderer's, or NULL for a renderer without a graphics card. */
bool scene_open(SDL_Renderer *renderer, SDL_GPUDevice *device);
void scene_close(void);
/* Whether it moves by itself, so that every frame is another picture. */
bool scene_moves(void);

/* `stage` is where it goes, in pixels of the window. */
void scene_draw(const SceneState *state, const SDL_FRect *stage);
/* How far the place at x, y of the picture is from there on the stage, because the table shifts with the
 * pointer: what is near more than what is far. */
SDL_FPoint scene_shift(const SceneState *state, float x, float y);
TableThing scene_thing_at(const SceneState *state, float x, float y);

/* The way down to the cross on the map, `seconds` after its start. Returns which of its pictures is shown,
 * or -1 once it is over. */
int scene_dive(float seconds, const SDL_FRect *stage);

typedef enum { SHEET_CARD, SHEET_TELEGRAM, SHEET_STAMPS, SHEET_COUNT } SceneSheet;
SDL_Texture *scene_sheet(SceneSheet sheet);

#endif
