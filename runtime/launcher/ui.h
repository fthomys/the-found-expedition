#ifndef FOUND_EXPEDITION_UI_H
#define FOUND_EXPEDITION_UI_H

#include <stdbool.h>

#include <SDL3/SDL.h>

/* The launcher's window and pen. Pages are drawn anew each frame, and an entry says it
 * was chosen as it is drawn. Positions are design pixels, scaled to the window. */
#define UI_W 960
#define UI_H 620

/* Where the two pages of the notebook can be written on. */
#define LEFT_X 84
#define RIGHT_X 526
#define PAGE_W 350
#define PAGE_TOP 72
#define PAGE_BOTTOM 548

typedef enum { FONT_TEXT, FONT_SMALL, FONT_ENTRY, FONT_HEAD, FONT_PLAY, FONT_TITLE, FONT_COUNT } UiFont;
/* Red is for the one thing that matters on a page and for what the pointer is on. */
typedef enum { INK, INK_PENCIL, INK_RED, INK_FADED, INK_COUNT } UiInk;

typedef struct {
    float x, y;
} UiPoint;

bool ui_open(const char *title);
void ui_close(void);
SDL_Window *ui_window(void);

void ui_event(const SDL_Event *event);
void ui_begin(void);
/* Another page follows: the keyboard starts at its first entry. */
void ui_new_page(void);
/* True when the frame reacted to something, so that the next one should follow at once. */
bool ui_end(void);
/* Pressed since the last frame, and not taken by an entry. */
bool ui_key(SDL_Keycode key);
/* For test scripts: a click at a place, and the next frame saved as a BMP file. */
void ui_click(float x, float y);
void ui_shot(const char *path);
/* While on, entries are faded and do nothing. */
void ui_disabled(bool on);

float ui_text_width(UiFont font, const char *text);
float ui_line_height(UiFont font);
/* x, y is the top left of the line. Returns its width. */
float ui_text(UiFont font, float x, float y, UiInk ink, const char *text);
void ui_text_centred(UiFont font, float x, float y, UiInk ink, const char *text);
/* Wrapped at width w; returns the height. */
float ui_paragraph(UiFont font, float x, float y, float w, UiInk ink, const char *text);

/* A line and a ring drawn by hand, the same in every frame. */
void ui_line(float x0, float y0, float x1, float y1, float width, UiInk ink);
void ui_ring(float x, float y, float rx, float ry, float width, UiInk ink);
/* A curve through the points. `done` from 0 to 1 is how much of it is drawn; with dashes
 * it is a route on a map. */
void ui_curve(const UiPoint *points, int count, float width, UiInk ink, bool dashed, float done);
/* Where that curve is after `done` of its length. */
UiPoint ui_curve_at(const UiPoint *points, int count, float done);
void ui_cross(float x, float y, float size, float width, UiInk ink);

/* A line of writing to choose: with the mouse, or with Tab or the arrow keys and Enter. */
bool ui_entry(UiFont font, float x, float y, const char *label);
/* A setting with its value: 1 for the next value, -1 for the one before. With the mouse on
 * the value's halves, with the keyboard by Left, Right and Enter. */
int ui_option(float x, float y, float w, const char *caption, const char *value, bool *pointed);
/* The same as one of several, with a ring around the mark of the chosen one. */
bool ui_choice(float x, float y, const char *label, bool chosen);
/* A slip of paper taped onto the page, turned by `degrees`: a heading, a line in pencil and
 * an entry, which the whole slip answers to. x, y is its top left before it turns. */
bool ui_note(float x, float y, float degrees, const char *head, const char *line, const char *label);
float ui_note_width(const char *head, const char *line, const char *label);

#endif
