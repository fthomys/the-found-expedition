#ifndef FOUND_EXPEDITION_TABLE_PLACES_H
#define FOUND_EXPEDITION_TABLE_PLACES_H

/* Written by tools/launcher_art.py: where everything on the launcher's table is, in a picture of
 * 1920x1080. The things are in the order of their numbers in assets/launcher/things.png. */
typedef enum {
    THING_NONE, THING_PLAY, THING_DISCS, THING_SAVES, THING_DISCORD, THING_GITHUB, THING_CONTROLS, THING_SOUND, THING_PICTURE, THING_QUIT, THING_TOOLS, THING_SETTINGS,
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
    PAPER_COUNT
} TablePaper;

/* Left, top, width, height. */
#define TABLE_TELEGRAM_BOX { 1315, 833, 390, 231 }

/* The brightest number in each picture of light. */
#define MOON_SCALE "1.0"
#define LAMP_SCALE "4.0"
#define FIRE_SCALE "2.0"

#define DIVE_FRAMES 192
#define RISE_FRAMES 60

/* The corners of the papers in each picture of the way down to the map and of the way up to the
 * grove, the first of which is the table as it always is: top left, top right, bottom right, bottom
 * left. Zeros for a paper behind the camera. */
extern const float dive_papers[DIVE_FRAMES][PAPER_COUNT][8];
extern const float rise_papers[RISE_FRAMES][PAPER_COUNT][8];

#define WAY_PLACES 65
/* Before this much of it the red way on the map is still under the compass. */
#define WAY_BEGIN 0.203f

/* Where the end of the red way is while it grows, in equal steps from none of it to all. */
extern const short way_places[WAY_PLACES][2];

/* What hangs in the grove, and where it is on its sheet: left, top, width, height. */
typedef enum {
    BOARD_PLANK_0,
    BOARD_PLANK_1,
    BOARD_PLANK_2,
    BOARD_PLANK_3,
    BOARD_ARROW_0,
    BOARD_ARROW_1,
    BOARD_ARROW_2,
    BOARD_ARROW_3,
    BOARD_HEADER,
    BOARD_ROPE,
    BOARD_KNOT,
    BOARD_END,
    BOARD_NAIL,
    BOARD_PEG,
    BOARD_HAMMER,
    BOARD_DISC,
    BOARD_BRUSH,
    BOARD_COG,
    BOARD_FOLDER,
    BOARD_BOOK,
    BOARD_SPYGLASS,
    BOARD_GLASS,
    BOARD_CHEST,
    BOARD_AXE,
    BOARD_PHOTO_0,
    BOARD_PHOTO_1,
    BOARD_PHOTO_2,
    BOARD_PHOTO_3,
    BOARD_TITLE,
    BOARD_COUNT
} BoardPart;

#define BOARDS_W 1310
#define BOARDS_H 1390
extern const short board_parts[BOARD_COUNT][4];

/* How far it is to the edge of each thing: left, top, width and height on the stage, left and top on
 * outlines.png. There 128 is the edge, more is outside, and so many numbers are one pixel of the stage. */
#define OUTLINE_STEPS "7.4"
#define OUTLINES_W 2048
#define OUTLINES_H 1263
extern const short thing_outlines[THING_COUNT][6];

#endif
