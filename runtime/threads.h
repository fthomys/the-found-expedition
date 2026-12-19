#ifndef FOUND_EXPEDITION_THREADS_H
#define FOUND_EXPEDITION_THREADS_H

/* Prints the call stack of every thread every `seconds`, with guest function
 * names. The toolkit's watchdog only sees the main thread, which in this game
 * sleeps while a second one runs the game. */
void threads_dump_every(int seconds);

#endif
