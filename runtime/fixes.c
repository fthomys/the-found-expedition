#include "fixes.h"

#include <math.h>

#include "recomp_types.h"
#include "settings.h"

/* Harry's object. */
enum {
    VELOCITY = 0x330, HEADING = 0x33C, WANTED_HEADING = 0x340, STATE = 0x3DC,
    CAMERA_SIDE = 0x440, CAMERA_BACK = 0x44C, STICK_FRONT = 0xB80, STICK_SIDE = 0xB84
};
enum { STATE_WALKRUN = 0x08, STATE_IDLETURN = 0x24 };

/* From this angle on a change of direction is a turn and not a curve: cos 60 degrees. */
static const float TURN = 0.5f;
static const float STICK_HELD = 0.3f;

void fix_quick_turn(void)
{
    const uint32_t harry = g_ecx, state = MEM16(harry + STATE);
    const float front = MEMF(harry + STICK_FRONT), side = MEMF(harry + STICK_SIDE);
    float x, y, length, speed;

    if (!setting(SETTING_QUICK_TURN) || (state != STATE_WALKRUN && state != STATE_IDLETURN))
        return;
    /* Where the stick points in the world, as the game works it out. */
    x = side * MEMF(harry + CAMERA_SIDE) - front * MEMF(harry + CAMERA_BACK);
    y = side * MEMF(harry + CAMERA_SIDE + 4) - front * MEMF(harry + CAMERA_BACK + 4);
    length = sqrtf(x * x + y * y);
    if (length < STICK_HELD)
        return;
    x /= length;
    y /= length;
    /* The game may keep the wanted direction for one more frame and turn him back to it. */
    if (y * cosf(MEMF(harry + HEADING)) - x * sinf(MEMF(harry + HEADING)) < TURN)
        MEMF(harry + HEADING) = MEMF(harry + WANTED_HEADING) = atan2f(-x, y);
    speed = hypotf(MEMF(harry + VELOCITY), MEMF(harry + VELOCITY + 4));
    if (x * MEMF(harry + VELOCITY) + y * MEMF(harry + VELOCITY + 4) < TURN * speed) {
        MEMF(harry + VELOCITY) = x * speed;
        MEMF(harry + VELOCITY + 4) = y * speed;
    }
}

/* An explorer's object. */
enum { IDOL_TAKEN = 0x70C };

void fix_explorer_leaves(uint32_t explorer)
{
    if (MEM8(explorer + IDOL_TAKEN))
        g_eax = 1;
}
