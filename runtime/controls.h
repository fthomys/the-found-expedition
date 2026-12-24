#ifndef FOUND_EXPEDITION_CONTROLS_H
#define FOUND_EXPEDITION_CONTROLS_H

/* The keyboard and the mouse in the game. It asks for what the player wants by the name of an action, such as
 * JUMP or CANCEL (docs/game-notes/controls.md), so a key stands for actions and not for a button of the
 * controller: Escape pauses in a level and goes back in a menu. The window's thread hands over what is
 * pressed, the game's thread takes it once a frame. */

#include <stdbool.h>
#include <stdint.h>

#include "button_pictures.h"

union SDL_Event;
struct SDL_Window;

typedef struct {
    uint32_t pads;              /* points to the list of the four controllers */
    uint32_t make_actions;      /* the function that makes actions from a controller's state */
    uint32_t menu_moved;        /* points to the function that plays the sound of another menu item */
    /* The virtual methods of an item that is only a text, and of the two kinds with a value to change. */
    uint32_t text_item, choice, slider;
    uint32_t atari;             /* points to the emulator of the Atari games */
} ControlAddresses;

/* On entry of the function that reads all controllers, once a frame. */
void controls_frame(void);
/* In place of make_actions. */
void controls_feed(const ControlAddresses *game);
/* On entry of the function that reads Harry's controls: he can be moved now. */
void controls_harry(void);
/* On entry of the follow camera's frame. */
void controls_camera(void);
/* On entry of the frame of aiming with the sling, and of holding something to throw. */
void controls_aim(void);
/* On entry of the frame of a menu page or a question: the pointer chooses among its items. */
void controls_page(const ControlAddresses *game);

/* On entry of the frame of a question that is a window of its own, such as whether to overwrite a saved game. */
void controls_question(const ControlAddresses *game);

/* The window's thread. */
void controls_event(const union SDL_Event *event);
void controls_window(struct SDL_Window *window);
/* A controller was used, on any thread. */
void controls_pad_used(void);
/* Another app is in front, or the screen is off, as on a phone. In a level the game opens its pause menu, and a
 * few frames later it stands still until the player is back. On any thread. */
void controls_away(bool away);
/* Whether the keyboard or the mouse was used last, or a finger. */
bool controls_by_keys(void);
bool controls_by_touch(void);
/* For touch.c, on the window's thread: a finger is on the screen; and where one is in a menu, in pixels of the
 * window, and that it lets go there. */
void controls_touched(void);
void controls_tap(float x, float y, bool done);
/* What a controller's buttons do in this frame. */
ButtonMeaning controls_meaning(void);

/* For tests: "w+space" for so many milliseconds, and a movement of the mouse. */
bool controls_test_keys(const char *names, int milliseconds);
void controls_test_mouse(int x, int y);
void controls_test_point(float x, float y);
/* A finger goes "down", "move"s or goes "up" at x, y, from 0 to 1, on the screen of a phone. */
bool controls_test_finger(int finger, const char *what, float x, float y);

#endif
