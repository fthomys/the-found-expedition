#ifndef FOUND_EXPEDITION_SCENE_H
#define FOUND_EXPEDITION_SCENE_H

#include <stdbool.h>

#include <SDL3/SDL.h>

#include "table_places.h"

/* The table behind everything, and the grove behind the table. The graphics card adds up their light in every
 * frame; without one a place is put together once, and again when something on it changes. */
#define STAGE_W 1920
#define STAGE_H 1080

typedef enum { PLACE_TABLE, PLACE_GROVE, PLACES } ScenePlace;

typedef struct {
    ScenePlace place;
    float time;         /* in seconds */
    float lamp;         /* 0 is out */
    float way;          /* how much of the way on the map is red */
    float x, y;         /* the pointer, on the stage */
    float sway;         /* how much the place shifts with it, 0 to 1 */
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
/* Goes on with the last picture beside the stage, on a screen of another shape: mirrored, out of focus and into the dark. */
void scene_margins(const SDL_FRect *stage, float width, float height);
/* How far what is at x, y of the picture is from there on the stage, because all of it shifts with the
 * pointer: what is near more than what is far. */
SDL_FPoint scene_shift(const SceneState *state, float x, float y);
TableThing scene_thing_at(const SceneState *state, float x, float y);
/* The middle of all that is seen of it. */
SDL_FPoint scene_thing_middle(TableThing thing);

/* A picture of the way down to the cross on the map, or of the way up from the table to the grove.
 * `light` is 0 in the dark. Returns the number of the one it drew, which is an earlier one while this is not read yet,
 * or -1 when there is none. */
typedef enum { FILM_DIVE, FILM_RISE, FILMS } SceneFilm;
int scene_film(SceneFilm film, int number, float light, const SDL_FRect *stage);
/* Has this one and those after it read in the background, or with `step` -1 those before it. */
void scene_film_ahead(SceneFilm film, int number, int step);

/* SHEET_BOARDS has the light of the moon in its upper half, and in the lower one that of the lamp without
 * anything solid, so that it only adds to what is there. */
typedef enum { SHEET_CARD, SHEET_TELEGRAM, SHEET_STAMPS, SHEET_BOARDS, SHEET_COUNT } SceneSheet;
SDL_Texture *scene_sheet(SceneSheet sheet);

#endif
