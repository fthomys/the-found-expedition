#ifndef FE_GPU_TIMING_H
#define FE_GPU_TIMING_H

#include <stdint.h>

/* Where the time of a frame goes. With FE_SLOW_FRAMES=25 every frame that takes longer than
 * 25 ms is logged with what it did; tools/slow_frames.py reads that. */
typedef enum {
    TIME_DRAWING,               /* all of the renderer, with the others in it */
    TIME_SHADERS, TIME_PIPELINES, TIME_TEXTURES,
    TIME_WAITING,               /* for the card to be done with older frames */
    TIME_READING,               /* pictures back from the card */
    TIMES
} TimeOf;

/* With FE_FRAME_TIMES=FILE each of these becomes a line there: what, when it began and
 * ended in ms, and how many vertical blanks the game had seen. */
typedef enum {
    MOMENT_GAME,                /* the game is done with a frame */
    MOMENT_DRAWN,               /* the renderer hands it over */
    MOMENT_SHOWN,               /* the window gives it to the screen */
    MOMENT_FILM                 /* a film has its next picture */
} Moment;

/* What the renderer did in the last whole second, for the frame rate's lines. */
typedef struct {
    uint32_t frames;
    uint64_t spent[TIMES];      /* ns */
    uint32_t count[TIMES];
} TimingSecond;
void timing_last_second(TimingSecond *second);

void timing_moment(Moment what, uint64_t start);
uint64_t timing_start(void);
void timing_end(TimeOf what, uint64_t start);
void timing_frame(void);

#endif
