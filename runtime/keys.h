#ifndef FOUND_EXPEDITION_KEYS_H
#define FOUND_EXPEDITION_KEYS_H

/* What the player does with the keyboard and the mouse, and with which keys. Every act has two of them,
 * kept in settings.ini as key-<name> and key-<name>-2. */

#include <stdbool.h>
#include <stddef.h>

#include <SDL3/SDL_scancode.h>

/* A key is SDL's scancode, which names a place on the keyboard: W, A, S and D stay together on a French one.
 * The mouse comes behind. 0 is no key. */
enum {
    MOUSE_LEFT = SDL_SCANCODE_COUNT + 1, MOUSE_MIDDLE, MOUSE_RIGHT, MOUSE_BACK, MOUSE_FORWARD,
    MOUSE_WHEEL_UP, MOUSE_WHEEL_DOWN, KEY_CODES
};

/* X(name, name in settings.ini, our key, the one of the PC version of 2004). Both count at first, so that a
 * player of that version finds its keys and another one does not need a number pad. */
#define KEY_ACTS(X) \
    X(FORWARD, "forward", SDL_SCANCODE_W, 0) \
    X(BACK, "back", SDL_SCANCODE_S, 0) \
    X(LEFT, "left", SDL_SCANCODE_A, 0) \
    X(RIGHT, "right", SDL_SCANCODE_D, 0) \
    X(JUMP, "jump", SDL_SCANCODE_SPACE, SDL_SCANCODE_KP_2) \
    X(CROUCH, "crouch", SDL_SCANCODE_LCTRL, SDL_SCANCODE_KP_8) \
    X(SNEAK, "sneak", SDL_SCANCODE_C, SDL_SCANCODE_KP_3) \
    X(STRIKE, "strike", MOUSE_LEFT, SDL_SCANCODE_KP_4) \
    X(RUN, "run", SDL_SCANCODE_LSHIFT, SDL_SCANCODE_KP_6) \
    X(USE, "use", MOUSE_RIGHT, 0) \
    X(LOOK, "look", SDL_SCANCODE_R, SDL_SCANCODE_KP_1) \
    X(TURN_LEFT, "turn-left", SDL_SCANCODE_Q, SDL_SCANCODE_KP_7) \
    X(TURN_RIGHT, "turn-right", SDL_SCANCODE_E, SDL_SCANCODE_KP_9) \
    X(ITEM_UP, "item-up", SDL_SCANCODE_1, 0) \
    X(ITEM_RIGHT, "item-right", SDL_SCANCODE_2, 0) \
    X(ITEM_DOWN, "item-down", SDL_SCANCODE_3, 0) \
    X(ITEM_LEFT, "item-left", SDL_SCANCODE_4, 0) \
    X(ITEM_NEXT, "item-next", MOUSE_WHEEL_DOWN, 0) \
    X(ITEM_BEFORE, "item-before", MOUSE_WHEEL_UP, 0) \
    X(ITEMS, "items", SDL_SCANCODE_TAB, SDL_SCANCODE_KP_5) \
    X(HANDS_UP, "hands-up", SDL_SCANCODE_UP, 0) \
    X(HANDS_DOWN, "hands-down", SDL_SCANCODE_DOWN, 0) \
    X(HANDS_LEFT, "hands-left", SDL_SCANCODE_LEFT, 0) \
    X(HANDS_RIGHT, "hands-right", SDL_SCANCODE_RIGHT, 0)

#define KEY_ID(name, text, first, second) KEY_##name,
typedef enum { KEY_ACTS(KEY_ID) KEYS } KeyAct;
#undef KEY_ID

/* The key of an act, `which` is 0 or 1. */
int key_of(KeyAct act, int which);
/* Gives an act a key, which any other act that had it loses. */
void key_change(KeyAct act, int which, int code);

/* KEYS_2004 has only the keys of that version, whose mouse did nothing. */
typedef enum { KEYS_OURS, KEYS_2004, KEYS_OWN } KeySet;
KeySet key_set(void);
/* KEYS_OWN changes nothing. */
void key_set_change(KeySet set);

/* What the act is called, in a language of disc.h, in Latin-1. */
const char *key_act_name(KeyAct act, int language);
/* What stands on the key, in UTF-8: the letter of the player's own layout. "" for no key. */
void key_name(char *out, size_t size, int code, int language);

/* Which key an event presses, 0 for none and for Escape and the keys of window.c, which have their use. */
union SDL_Event;
int key_pressed_by(const union SDL_Event *event);

#endif
