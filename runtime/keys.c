#include "keys.h"

#include <string.h>

#include <SDL3/SDL.h>

#include "disc.h"
#include "settings.h"

#define KEY_ROW(name, text, first, second) { first, second },
static const int standard[KEYS][2] = { KEY_ACTS(KEY_ROW) };

static const char *const names[KEYS][LANGUAGES] = {
    [KEY_FORWARD] = { "Forward", "Vorw\xE4rts", "Avancer" },
    [KEY_BACK] = { "Back", "R\xFC" "ckw\xE4rts", "Reculer" },
    [KEY_LEFT] = { "Left", "Links", "Gauche" },
    [KEY_RIGHT] = { "Right", "Rechts", "Droite" },
    [KEY_JUMP] = { "Jump", "Springen", "Sauter" },
    [KEY_STRIKE] = { "Strike", "Schlagen", "Frapper" },
    [KEY_USE] = { "Use Item, Aim", "Benutzen, Zielen", "Utiliser, viser" },
    [KEY_RUN] = { "Super Run", "Supersprint", "Super course" },
    [KEY_CROUCH] = { "Crouch", "Ducken", "S'accroupir" },
    [KEY_SNEAK] = { "Sneak", "Schleichen", "Marche furtive" },
    [KEY_LOOK] = { "Look Around", "Umsehen", "Regarder" },
    [KEY_TURN_LEFT] = { "Turn Camera Left", "Kamera links", "Cam\xE9ra \xE0 gauche" },
    [KEY_TURN_RIGHT] = { "Turn Camera Right", "Kamera rechts", "Cam\xE9ra \xE0 droite" },
    [KEY_ITEM_UP] = { "Item Above", "Gegenstand oben", "Objet en haut" },
    [KEY_ITEM_RIGHT] = { "Item on the Right", "Gegenstand rechts", "Objet \xE0 droite" },
    [KEY_ITEM_DOWN] = { "Item Below", "Gegenstand unten", "Objet en bas" },
    [KEY_ITEM_LEFT] = { "Item on the Left", "Gegenstand links", "Objet \xE0 gauche" },
    [KEY_ITEM_NEXT] = { "Next Item", "Gegenstand vor", "Objet suivant" },
    [KEY_ITEM_BEFORE] = { "Item Before", "Gegenstand zur\xFC" "ck", "Objet pr\xE9" "c\xE9" "dent" },
    [KEY_ITEMS] = { "Items with Arrows", "Pfeile: Gegenstand", "Fl\xE8" "ches : objets" },
    [KEY_HANDS_UP] = { "Hands Up", "H\xE4nde hoch", "Mains en haut" },
    [KEY_HANDS_DOWN] = { "Hands Down", "H\xE4nde runter", "Mains en bas" },
    [KEY_HANDS_LEFT] = { "Hands Left", "H\xE4nde links", "Mains \xE0 gauche" },
    [KEY_HANDS_RIGHT] = { "Hands Right", "H\xE4nde rechts", "Mains \xE0 droite" },
};

static SettingId id_of(KeyAct act, int which)
{
    return (SettingId)(SETTING_KEYS + 2 * (int)act + which);
}

int key_of(KeyAct act, int which)
{
    return setting(id_of(act, which));
}

void key_change(KeyAct act, int which, int code)
{
    for (int i = 0; code && i < KEYS; i++)
        for (int k = 0; k < 2; k++)
            if ((i != (int)act || k != which) && key_of((KeyAct)i, k) == code)
                setting_change(id_of((KeyAct)i, k), 0);
    setting_change(id_of(act, which), code);
}

static int key_in(KeySet set, KeyAct act, int which)
{
    /* What has no second key is the same in both, but for what the old version did not have. */
    static const bool new_here[KEYS] = {
        [KEY_USE] = true, [KEY_ITEM_UP] = true, [KEY_ITEM_RIGHT] = true, [KEY_ITEM_DOWN] = true,
        [KEY_ITEM_LEFT] = true, [KEY_ITEM_NEXT] = true, [KEY_ITEM_BEFORE] = true
    };

    if (set == KEYS_OURS)
        return standard[act][which];
    return which || new_here[act] ? 0 : standard[act][1] ? standard[act][1] : standard[act][0];
}

static bool is_set(KeySet set)
{
    for (int i = 0; i < KEYS; i++)
        for (int k = 0; k < 2; k++)
            if (key_of((KeyAct)i, k) != key_in(set, (KeyAct)i, k))
                return false;
    return true;
}

KeySet key_set(void)
{
    return is_set(KEYS_OURS) ? KEYS_OURS : is_set(KEYS_2004) ? KEYS_2004 : KEYS_OWN;
}

void key_set_change(KeySet set)
{
    if (set == KEYS_OWN)
        return;
    for (int i = 0; i < KEYS; i++)
        for (int k = 0; k < 2; k++)
            if (key_of((KeyAct)i, k) != key_in(set, (KeyAct)i, k))
                setting_change(id_of((KeyAct)i, k), key_in(set, (KeyAct)i, k));
    setting_change(SETTING_MOUSE_CAMERA, set == KEYS_OURS);
}

const char *key_act_name(KeyAct act, int language)
{
    return names[act][language];
}

void key_name(char *out, size_t size, int code, int language)
{
    static const struct { int code; const char *name[LANGUAGES]; } own[] = {
        { MOUSE_LEFT, { "Left Mouse", "Linke Maustaste", "Clic gauche" } },
        { MOUSE_MIDDLE, { "Middle Mouse", "Mittlere Maustaste", "Clic du milieu" } },
        { MOUSE_RIGHT, { "Right Mouse", "Rechte Maustaste", "Clic droit" } },
        { MOUSE_BACK, { "Mouse 4", "Maustaste 4", "Souris 4" } },
        { MOUSE_FORWARD, { "Mouse 5", "Maustaste 5", "Souris 5" } },
        { MOUSE_WHEEL_UP, { "Wheel Up", "Mausrad hoch", "Molette haut" } },
        { MOUSE_WHEEL_DOWN, { "Wheel Down", "Mausrad runter", "Molette bas" } },
        { SDL_SCANCODE_SPACE, { "Space", "Leertaste", "Espace" } },
        { SDL_SCANCODE_LSHIFT, { "Left Shift", "Umschalt links", "Maj gauche" } },
        { SDL_SCANCODE_RSHIFT, { "Right Shift", "Umschalt rechts", "Maj droite" } },
        { SDL_SCANCODE_LCTRL, { "Left Ctrl", "Strg links", "Ctrl gauche" } },
        { SDL_SCANCODE_RCTRL, { "Right Ctrl", "Strg rechts", "Ctrl droite" } },
        { SDL_SCANCODE_LALT, { "Left Alt", "Alt links", "Alt gauche" } },
        { SDL_SCANCODE_RALT, { "Right Alt", "Alt Gr", "Alt Gr" } },
        { SDL_SCANCODE_RETURN, { "Enter", "Eingabe", "Entr\xC3\xA9" "e" } },
        { SDL_SCANCODE_ESCAPE, { "Esc", "Esc", "Echap" } },
        { SDL_SCANCODE_BACKSPACE, { "Backspace", "R\xC3\xBC" "cktaste", "Retour" } },
        { SDL_SCANCODE_CAPSLOCK, { "Caps Lock", "Feststelltaste", "Verr. maj" } },
        { SDL_SCANCODE_UP, { "Arrow Up", "Pfeil hoch", "Fl\xC3\xA8" "che haut" } },
        { SDL_SCANCODE_DOWN, { "Arrow Down", "Pfeil runter", "Fl\xC3\xA8" "che bas" } },
        { SDL_SCANCODE_LEFT, { "Arrow Left", "Pfeil links", "Fl\xC3\xA8" "che gauche" } },
        { SDL_SCANCODE_RIGHT, { "Arrow Right", "Pfeil rechts", "Fl\xC3\xA8" "che droite" } },
        { SDL_SCANCODE_INSERT, { "Insert", "Einfg", "Inser" } },
        { SDL_SCANCODE_DELETE, { "Delete", "Entf", "Suppr" } },
        { SDL_SCANCODE_HOME, { "Home", "Pos1", "Orig." } },
        { SDL_SCANCODE_END, { "End", "Ende", "Fin" } },
        { SDL_SCANCODE_PAGEUP, { "Page Up", "Bild hoch", "Page haut" } },
        { SDL_SCANCODE_PAGEDOWN, { "Page Down", "Bild runter", "Page bas" } },
    };

    out[0] = 0;
    if (code <= 0 || code >= KEY_CODES)
        return;
    for (size_t i = 0; i < SDL_arraysize(own); i++)
        if (own[i].code == code) {
            SDL_strlcpy(out, own[i].name[language], size);
            return;
        }
    /* A French keyboard has the digits above other signs. */
    if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_0)
        SDL_snprintf(out, size, "%d", (code - SDL_SCANCODE_1 + 1) % 10);
    else if (code >= SDL_SCANCODE_KP_1 && code <= SDL_SCANCODE_KP_0)
        SDL_snprintf(out, size, "Num %d", (code - SDL_SCANCODE_KP_1 + 1) % 10);
    else if (code < SDL_SCANCODE_COUNT) {
        const SDL_Keycode key = SDL_GetKeyFromScancode((SDL_Scancode)code, SDL_KMOD_NONE, false);

        /* Our fonts end with Latin-1. For a Greek or Cyrillic letter, or one an accent got onto, the place's name. */
        SDL_strlcpy(out, key > 0xFF && !(key & (SDLK_SCANCODE_MASK | SDLK_EXTENDED_MASK))
                    ? SDL_GetScancodeName((SDL_Scancode)code) : SDL_GetKeyName(key), size);
    }
}

int key_pressed_by(const SDL_Event *event)
{
    static const int buttons[] = { 0, MOUSE_LEFT, MOUSE_MIDDLE, MOUSE_RIGHT, MOUSE_BACK, MOUSE_FORWARD };

    switch (event->type) {
    case SDL_EVENT_KEY_DOWN:
        if (event->key.repeat || event->key.scancode == SDL_SCANCODE_ESCAPE
            || (event->key.scancode >= SDL_SCANCODE_F1 && event->key.scancode <= SDL_SCANCODE_F12))
            return 0;
        return (int)event->key.scancode;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        return event->button.button < SDL_arraysize(buttons) ? buttons[event->button.button] : 0;
    case SDL_EVENT_MOUSE_WHEEL:
        return event->wheel.y > 0 ? MOUSE_WHEEL_UP : event->wheel.y < 0 ? MOUSE_WHEEL_DOWN : 0;
    default:
        return 0;
    }
}
