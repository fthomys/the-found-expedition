#ifndef FE_WINDOW_H
#define FE_WINDOW_H

/* Runs the game on a thread of its own and shows its pictures from the calling
 * one, which has to be the process's first thread on macOS. Without `visible`
 * no window opens. Returns what `game` returned; closing the window ends the
 * process. Call after gpu_start(). */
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
