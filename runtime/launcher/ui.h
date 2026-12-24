#ifndef FOUND_EXPEDITION_UI_H
#define FOUND_EXPEDITION_UI_H

#include <stdbool.h>

#include <SDL3/SDL.h>

#include "../button_pictures.h"
#include "scene.h"

/* The launcher's window and pen. Pages are drawn anew each frame, and an entry says it was chosen as
 * it is drawn. Positions are pixels of a stage of 1920x1080, scaled to the window, or of the paper
 * that ui_paper() chose. */

/* Where the card can be written on, which leaves the map in view. Its height is up to the page. */
#define NOTE_X 680
#define NOTE_W 640

typedef enum {
    FONT_TEXT, FONT_SMALL, FONT_NOTE, FONT_STEP,        /* by hand */
    FONT_ENTRY, FONT_TAB, FONT_HEAD, FONT_PLAY,         /* the title's letters */
    FONT_COUNT
} UiFont;
/* Red is for the one thing that matters on a page and for what the pointer is on. */
typedef enum {
    INK, INK_PENCIL, INK_RED, INK_FADED, INK_WHITE,
    INK_THIN, INK_PAINT, INK_BLUE, INK_RING,            /* on the papers of the table */
    INK_STAMP_RED, INK_STAMP_BLUE, INK_STAMP_GREEN, INK_STAMP_VIOLET,
    INK_CREAM, INK_CREAM_FADED, INK_AMBER, INK_BURNT,   /* on wood: paint, and the dark edge below it */
    INK_COUNT
} UiInk;

/* `driver` is SDL's name of a graphics interface, or NULL for the first that works. */
bool ui_open(const char *title, const char *driver);
void ui_close(void);
SDL_Window *ui_window(void);
/* Gives the graphics card's memory back while the window is hidden, and takes it again. */
void ui_rest(void);
void ui_wake(void);
/* Whether every frame is another picture. */
bool ui_moves(void);
/* While on, nothing takes time: pages are there at once. On in tests and where the system asks for it. */
void ui_calm(bool on);
void ui_event(const SDL_Event *event);
/* `way` is how much of the way on the map is red, `lamp` how bright the lamp burns. Another place than before
 * is reached after a flight. */
void ui_begin(float way, float lamp, ScenePlace place);
/* Whether it is reached, and how much of the way to the grove is behind us, 0 to 1. */
bool ui_there(void);
float ui_risen(void);
/* Another page follows: the keyboard and the controller start at this thing, or at the first entry for THING_NONE. */
void ui_new_page(TableThing start);
/* Instead at the entry with this number, counted as they are drawn. */
void ui_start_at(int entry);
/* The thing that was chosen last. */
TableThing ui_opened(void);
/* What was drawn in this frame so far is only to be seen, not to be chosen. */
void ui_forget_entries(void);
/* True when the next frame should follow at once. */
bool ui_end(void);
/* Pressed since the last frame, and not taken by an entry. */
bool ui_key(SDL_Keycode key);

/* Turned since the last frame: below 0 is down, to what follows. */
int ui_wheel(void);

/* What keys and controllers both ask for. */
typedef enum { UI_BACK, UI_PLAY, UI_BEFORE, UI_AFTER } UiWish;
void ui_ask(UiWish wish);
bool ui_asked(UiWish wish);
/* On to the entry that lies in this direction. Where nothing is marked yet, and for 0, 0, only marks one.
 * `held` is for a direction that is kept down: it does not run through the values of a setting. */
void ui_go(int x, int y, bool held);
/* Chooses the entry that is marked. */
void ui_press(void);
/* Nothing is marked on this page until a key or a button is used. */
void ui_unmark(void);
/* The label of the marked entry, or "". */
const char *ui_marked(void);
/* The signs of the controller that is in use. Counts until a key or the mouse is used. */
void ui_controller(ButtonStyle style);
/* Whether neither mouse nor keyboard was used yet. */
bool ui_untouched(void);
/* The button for a wish, as this controller has it. Nothing while none is in use. */
void ui_button(UiWish wish, float x, float y);

/* For test scripts: the pointer or a click at a place, the entry with this label, and the next frame saved as a BMP file. */
void ui_point(float x, float y);
void ui_click(float x, float y);
void ui_choose(const char *label);
bool ui_choosing(void);
void ui_shot(const char *path);
/* While on, entries are faded and do nothing. */
void ui_disabled(bool on);

/* What follows lies on this paper, which is w x h. False while it cannot be seen. */
bool ui_paper(TablePaper paper, float w, float h);
/* What follows is where it says on the stage, and goes along with this paper when the table moves. */
bool ui_beside(TablePaper paper);
/* The same for what lies at this place of the table. */
void ui_near(float x, float y);
SDL_FPoint ui_shift(float x, float y);
/* Where a place of the surface that is chosen is on the stage. */
SDL_FPoint ui_on_stage(float x, float y);
/* What follows starts at x, y, turned and scaled, on the paper that is chosen. */
void ui_slip(float x, float y, float degrees, float scale);
void ui_flat(void);
/* What follows is w x h and lies between these corners of the stage, from the top left on clockwise. */
void ui_between(const float corners[8], float w, float h);
/* The card with the clip, which comes in from below and is `h` high from `y` on. What follows lies on it. */
void ui_card(float y, float h);

float ui_text_width(UiFont font, const char *text);
/* x is the left of the line, `middle` the height it stands at. Returns its width. */
float ui_text(UiFont font, float x, float middle, UiInk ink, const char *text);
/* The same in another size than the font has. */
float ui_sized(UiFont font, float size, float x, float middle, UiInk ink, const char *text);
/* Wrapped at width w, from its top on; returns the height. */
float ui_paragraph(UiFont font, float x, float y, float w, UiInk ink, const char *text);
/* A line and a ring drawn by hand, the same in every frame. */
void ui_line(float x0, float y0, float x1, float y1, float width, UiInk ink);
void ui_ring(float x, float y, float rx, float ry, float width, UiInk ink);
/* Over a photo: at 0 its picture is only a hint, at 1 all of it is there. */
void ui_undeveloped(float x, float y, float w, float h, float developed);
/* A part of a sheet, printed in this ink where it is white: the light on the paper stays. */
void ui_print(SceneSheet sheet, const SDL_FRect *part, float x, float y, float w, float h, UiInk ink);

/* A line of writing to choose: with the mouse, the keyboard or a controller. */
bool ui_entry(UiFont font, float x, float middle, const char *label);
/* An area to choose. `pointed` says that the mouse is on it or that it is marked. */
bool ui_area(float x, float y, float w, float h, const char *label, bool *pointed);
/* A thing on the table, which lights up, with a tag at x, y unless x is 0. */
bool ui_thing(TableThing thing, const char *label, float x, float y, float degrees);
/* A tag that only names something, which lies above it, or below it when `down` is set. */
void ui_tag(const char *label, float x, float y, float degrees, bool hot, bool down);
/* A small sign on a stick at the end of the red way on the map, always as wide as `widest` needs. */
void ui_way_sign(const char *label, const char *widest);
/* Lights a thing up that has its entries on it. */
void ui_light(TableThing thing);
/* The telegram, which comes in from the side, and what follows lies on it. */
bool ui_telegram(const char *label);

/* For what draws its own entries: boards.c. */
typedef struct {
    bool pointed, focused, chosen;
    bool clicked;               /* chosen with the mouse */
    float x, y;                 /* where the pointer is, or was for the click */
} UiTouch;
UiTouch ui_touch(float x, float y, float w, float h, const char *label);
/* The entry drawn last has a use of its own for Left and Right: they come as keys. */
void ui_takes_sides(void);
bool ui_is_disabled(void);
/* Around what the keyboard or the controller is on. */
void ui_frame(float x, float y, float w, float h);
void ui_shadow(float x, float y, float w, float h, float strength, float soft);
/* Points to the left when `size` is below 0. */
void ui_arrow(float x, float y, float size, UiInk ink);
void ui_dot(float x, float y, float radius, UiInk ink);
/* A part of a sheet in across x down patches, each corner as bright as `shade` says for its place on the stage. */
typedef SDL_FColor (*UiShade)(float x, float y, const void *of);
void ui_shaded(SceneSheet sheet, const SDL_FRect *part, const SDL_FRect *at, int across, int down, UiShade shade, const void *of);
/* Seconds since the last frame, or below 0 when nothing may take time; and since the start. */
float ui_passed(void);
float ui_now(void);
/* Something moves: another frame should follow. */
void ui_stir(void);
/* The pointer as the light follows it. */
SDL_FPoint ui_pointer(void);

/* While on, the table comes to rest where the way down begins. */
void ui_steady(bool on);
/* The way down to the cross on the map, in place of the table: what follows is drawn into it. False once
 * it is over. */
bool ui_dive(float seconds);
/* It is about to begin. */
void ui_dive_soon(void);
/* Black instead of everything that was drawn so far. */
void ui_dark(void);

#endif
