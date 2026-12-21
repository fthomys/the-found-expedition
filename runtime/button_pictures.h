#ifndef FOUND_EXPEDITION_BUTTON_PICTURES_H
#define FOUND_EXPEDITION_BUTTON_PICTURES_H

/* The game shows the buttons of the Xbox of 2001. For another controller its
 * pictures go in their place: the PlayStation 2's from the disc, and LB, RB, LT
 * and RT drawn here for the black, white, L and R the Xbox once had. */

typedef enum {
    BUTTONS_2001,               /* as the game has them */
    BUTTONS_XBOX,               /* LB, RB, LT and RT */
    BUTTONS_PLAYSTATION,
    BUTTONS_NINTENDO            /* B below, A to the right */
} ButtonStyle;

/* Settings value of `button-pictures`: 0 follows the controller, else a style + 1. */
enum { BUTTON_PICTURES_AUTOMATIC = 0 };

/* Makes our pictures; runs on the renderer's texture thread once the disc's
 * textures are known. */
void button_pictures_make(void);
/* The controller on port 1 is of this style. Any thread, as often as wanted. */
void button_pictures_use(ButtonStyle controller);

#endif
