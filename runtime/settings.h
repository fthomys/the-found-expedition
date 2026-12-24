#ifndef FOUND_EXPEDITION_SETTINGS_H
#define FOUND_EXPEDITION_SETTINGS_H

#include "keys.h"
#include "pad_buttons.h"

/* What the player can change, kept in settings.ini in the user folder. Each can
 * be read and changed at any time on any thread. */

typedef enum {
    SETTING_WINDOW_SIZE,        /* times 640x480 */
    SETTING_FULLSCREEN,         /* DisplayKind */
    SETTING_ORIGINAL_PICTURE,   /* as on the Xbox, whatever the ones below say */
    SETTING_WIDESCREEN,         /* the world fills a window wider than 4:3 */
    SETTING_RENDER_SCALE,       /* times 640x480, 0: as large as the window */
    SETTING_ANTI_ALIASING,      /* samples a pixel */
    SETTING_ANISOTROPY,
    SETTING_QUICK_START,        /* no legal notice, logos and film before the title */
    SETTING_QUICK_TURN,         /* Harry turns round at once */
    SETTING_LANGUAGE,           /* of the launcher. 0: the system's, 1: English, 2: German */
    SETTING_DISC,               /* played last. 0: none yet, then as in discs[] */
    SETTING_GRAPHICS,           /* 0: what suits the system, 1: Vulkan, 2: Direct3D 12 */
    SETTING_DISCORD,            /* the game on the player's Discord profile */
    SETTING_UPDATES,            /* UpdateChannel in launcher/update.h */
    SETTING_LOG_LEVEL,          /* LogLevel in log.h: what the launcher's log keeps */
    SETTING_SHOW_FRAME_RATE,    /* the frames a second at the top left */
    SETTING_SOUND_MODE,         /* SoundMode */
    SETTING_TEXTURE_PACKS,      /* 0 none, 1 all, else the key of one, see packs.h */
    SETTING_WRITE_TEXTURES,     /* the game's textures as PNG files, to make packs from */
    SETTING_BUTTON_PICTURES,    /* 0: the controller's, else ButtonStyle + 1 */
    SETTING_SHARPEN,            /* effects on the world, 0 (off) to 2 */
    SETTING_BLOOM,
    SETTING_COLORS,
    SETTING_REVERB,             /* 0 off, 1 as the place sounds, 2 stronger */
    SETTING_RUN_SPEED,          /* the developers' values, 0 as in 2004, 1 and 2 more */
    SETTING_JUMP_HEIGHT,
    SETTING_FALL_DAMAGE,        /* 0 as in 2004, 1 less, 2 none */
    SETTING_CAMERA_DISTANCE,
    SETTING_CHEAT_OUTFIT,       /* the game's cheats, 0 leaves each to the game */
    SETTING_CHEAT_SPEED,
    SETTING_CHEAT_CANTEEN,
    SETTING_CHEAT_HYPERPUNCH,
    SETTING_CHEAT_STINK_BOMBS,
    SETTING_CHEAT_ATARI,
    SETTING_DETAIL,             /* detail in the distance: 0 as in 2004, 1 more, 2 most */
    SETTING_FRAME_RATE,         /* frames a second: 0 the disc's 50 or 60, else 60 to FRAME_RATE_UNLIMITED */
    SETTING_VSYNC,              /* 1 a picture waits for the screen, 0 it is shown at once and may tear */
    SETTING_MOUSE_CAMERA,       /* the mouse turns the camera */
    SETTING_MOUSE_SPEED,        /* percent */
    SETTING_MOUSE_INVERT,       /* mouse forwards looks down */
    SETTING_CAMERA_RETURN,      /* seconds without the mouse until the game turns the camera again, 0: never */
    SETTING_TOUCH_SIZE,         /* of the buttons on a touch screen, percent */
    SETTING_TOUCH_OPACITY,      /* percent */
    SETTING_TOUCH_CAMERA,       /* how far a swipe turns it, percent */
    SETTING_TOUCH_FLIP,         /* the stick on the right, the buttons on the left */
    SETTING_KEYS,               /* two for each KeyAct */
    SETTING_PADS = SETTING_KEYS + 2 * KEYS,     /* one for each PadAct */
    SETTINGS = SETTING_PADS + PAD_ACT_COUNT
} SettingId;

/* -1 when there is none with this name. */
int settings_find(const char *name);
int setting_allows(SettingId id, int value);
int setting(SettingId id);
int setting_default(SettingId id);

/* Reads the file. What setting_override() has set stays. */
void settings_load(const char *folder);
/* For this run only. */
void setting_override(SettingId id, int value);
/* For good. Values that are not allowed are ignored. */
void setting_change(SettingId id, int value);

/* The most the paced blank has: the kernel's timer gives one a millisecond. */
enum { FRAME_RATE_UNLIMITED = 1000 };

/* Borderless is a window as large as the screen, full screen has the screen for itself. */
typedef enum { DISPLAY_WINDOW, DISPLAY_BORDERLESS, DISPLAY_FULLSCREEN } DisplayKind;

/* Automatic gives surround to a device with six channels or more, stereo to the rest. */
typedef enum { SOUND_AUTOMATIC, SOUND_STEREO, SOUND_SURROUND, SOUND_PRO_LOGIC, SOUND_MONO } SoundMode;

/* The picture as a whole: everything else about it follows from the first three. */
typedef enum { PICTURE_2004, PICTURE_GOOD, PICTURE_BEST, PICTURE_OWN } PictureStage;
PictureStage picture_stage(void);
/* PICTURE_OWN only leaves the picture of 2004. */
void picture_stage_change(PictureStage stage);

/* SDL's name of the chosen graphics interface, or NULL to let the program choose. */
const char *setting_graphics(void);

/* All of them in one line of the log. */
void settings_print(void);

/* Grows with every change. */
int settings_revision(void);

#endif
