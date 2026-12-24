#ifndef FE_WINDOW_H
#define FE_WINDOW_H

/* Runs `game` on a thread of its own and shows its pictures from this one, which has to be the process's
 * first on macOS. After gpu_start(). Returns what `game` returned; closing the window ends the process. */
/* With `wait` everything is loaded, but the window opens and the game begins only after a line on the input, for the
 * launcher, whose way down to the cross is seen meanwhile. Says "[WINDOW] open" then. */
int window_run(int (*game)(void), int visible, int wait);

/* What the frame rate's lines tell of the picture, on any thread. */
typedef struct {
    int width, height;          /* of the frame as the renderer drew it */
    float refresh;              /* of the screen the window is on, 0 when unknown */
} WindowNumbers;
void window_numbers(WindowNumbers *numbers);

/* Where a point of the window is in the game's picture of 4:3, 0 to 1 from its upper left corner on, as the game places its
 * menus; on a wide screen a point beside it is below 0 or above 1. The window's thread. */
void window_place(float x, float y, float *across, float *down);

/* Ends the program at once, on any thread. */
void window_close_game(void);

#endif
