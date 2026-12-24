#ifndef FOUND_EXPEDITION_BUTTON_PICTURES_H
#define FOUND_EXPEDITION_BUTTON_PICTURES_H

#include <stdbool.h>
#include <stdint.h>

#include <SDL3/SDL_gamepad.h>

/* Swaps the game's button pictures for those of another controller: the PlayStation 2's and the GameCube's
 * are on the disc, LB, RB, LT and RT come from button_art.c, keys and the mouse from key_art.c. */

typedef enum {
    BUTTONS_2001,               /* as the game has them */
    BUTTONS_XBOX,               /* LB, RB, LT and RT */
    BUTTONS_PLAYSTATION,
    BUTTONS_NINTENDO,           /* B below, A to the right, as on the Switch */
    BUTTONS_GAMECUBE,           /* A below, B to the left */
    BUTTONS_KEYS,               /* the player's keys and mouse */
    BUTTONS_TOUCH               /* the signs of the buttons on the screen */
} ButtonStyle;

/* What the buttons do now: in menus A chooses and B leads back, whatever they do in a level. On a Switch controller
 * the A it has is the one to the right. */
typedef enum { BUTTONS_IN_LEVEL, BUTTONS_IN_MENU, BUTTONS_IN_SWITCH_MENU, BUTTONS_IN_ATARI } ButtonMeaning;

/* Settings value of `button-pictures`: 0 follows the controller, else a style + 1. */
enum { BUTTON_PICTURES_AUTOMATIC = 0 };

/* By what its lowest face button says. */
ButtonStyle button_style_of(SDL_Gamepad *gamepad);
/* Of the controller on port 1, an Xbox one when there is none. */
ButtonStyle controller_style(void);
/* For tests, which have no controller: from now on it is of this style. */
void controller_test_style(ButtonStyle style);
/* The paddles of that one, a bit for each from PAD_PADDLE_1 on. */
uint32_t gamepad_paddles(void);

/* Makes our pictures; runs on the renderer's texture thread once the disc's
 * textures are known. */
void button_pictures_make(void);
/* What is played with is of this style. Any thread, as often as wanted. */
void button_pictures_use(ButtonStyle controller, ButtonMeaning meaning);

#endif
