#ifndef FOUND_EXPEDITION_TABLE_PLACES_H
#define FOUND_EXPEDITION_TABLE_PLACES_H

/* Written by tools/launcher_art.py: where everything on the launcher's table is, in a picture of
 * 1920x1080. The things are in the order of their numbers in assets/launcher/things.png. */
typedef enum {
    THING_NONE, THING_PLAY, THING_DISCS, THING_SAVES, THING_DISCORD, THING_CONTROLS, THING_SOUND, THING_PICTURE, THING_QUIT, THING_TOOLS,
    THING_COUNT
} TableThing;

typedef enum {
    PAPER_LEFT_PAGE,
    PAPER_RIGHT_PAGE,
    PAPER_PASSPORT,
    PAPER_TELEGRAM,
    PAPER_POSTCARD,
    PAPER_PHOTO_0,
    PAPER_PHOTO_1,
    PAPER_PHOTO_2,
    PAPER_PHOTO_3,
    PAPER_EAST,
    PAPER_COUNT
} TablePaper;

/* Left, top, width, height. */
#define TABLE_CARD_BOX { 298, 0, 1324, 1056 }
#define TABLE_TELEGRAM_BOX { 1519, 798, 401, 224 }

/* The brightest number in each picture of light. */
#define MOON_SCALE "1.0"
#define LAMP_SCALE "4.0"
#define FIRE_SCALE "2.0"

#define DIVE_FRAMES 48

/* The corners of the papers in each picture of the dive, the first of which is the table as it always
 * is: top left, top right, bottom right, bottom left. Zeros for a paper behind the camera. */
extern const float table_papers[DIVE_FRAMES][PAPER_COUNT][8];

#endif
