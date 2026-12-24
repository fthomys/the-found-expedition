#ifndef FOUND_EXPEDITION_SWITCH2_H
#define FOUND_EXPEDITION_SWITCH2_H

/* The Pro Controller of the Switch 2 on a cable, on Windows. It is a joystick there that SDL has no buttons for, and it
 * says nothing until it is told to. SDL's own way to it goes through libusb, which takes seconds to look around. */

#include <SDL3/SDL_gamepad.h>

/* Tells SDL which button is which. Before its gamepads are started. */
void switch2_teach(void);
/* A gamepad was opened: when it is one of these, starts its reports. Another program that has it, such as Steam, has
 * done so already. */
void switch2_opened(SDL_Gamepad *gamepad);
/* It sends what its sticks measure, and they neither rest in the middle nor reach the end of the range. Makes a stick's
 * value one from end to end; those of other controllers stay. */
Sint16 switch2_axis(SDL_Gamepad *gamepad, SDL_GamepadAxis axis, Sint16 value);

#endif
