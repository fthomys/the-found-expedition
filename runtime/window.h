#ifndef FE_WINDOW_H
#define FE_WINDOW_H

/* Runs `game` on a thread of its own and shows its pictures from this one, which has to be the process's
 * first on macOS. After gpu_start(). Returns what `game` returned; closing the window ends the process. */
int window_run(int (*game)(void), int visible);

/* What the frame rate's lines tell of the picture, on any thread. */
typedef struct {
    int width, height;          /* of the frame as the renderer drew it */
    float refresh;              /* of the screen the window is on, 0 when unknown */
} WindowNumbers;
void window_numbers(WindowNumbers *numbers);

/* Ends the program at once, on any thread. */
void window_close_game(void);

#endif
