#ifndef FE_WINDOW_H
#define FE_WINDOW_H

/* Runs the game on a thread of its own and shows its pictures from the calling
 * one, which has to be the process's first thread on macOS. Without `visible`
 * no window opens. Returns what `game` returned; closing the window ends the
 * process. Call after gpu_start(). */
int window_run(int (*game)(void), int visible, int size);

#endif
