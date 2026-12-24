#ifndef FOUND_EXPEDITION_DATA_FOLDER_H
#define FOUND_EXPEDITION_DATA_FOLDER_H

/* On Android the user folder is one the player chooses, so that a file manager and a computer reach the saved games
 * (docs/android.md). The discs and what is made from them stay in the app: nothing can be run from shared storage. */

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    FOLDER_ASKS,                /* the page is there and waits for the player */
    FOLDER_AWAY,                /* the player is on a page of Android */
    FOLDER_MOVES,
    FOLDER_READY,               /* everything is in data_folder() */
    /* What went wrong; the next step starts anew. */
    FOLDER_NO_ACCESS, FOLDER_TAKEN, FOLDER_ELSEWHERE, FOLDER_FAILED
} FolderState;

/* The folder that was chosen, once it can be written; false when the player has to be asked. */
bool data_folder_known(char *folder, size_t room);

/* `now` is the user folder in use, whose files move along. */
void data_folder_ask(const char *now);
/* What is offered, and whether that is one that was lost. */
const char *data_folder(void);
bool data_folder_lost(void);
/* Whether there is something to move. */
bool data_folder_holds(void);

void data_folder_use(void);
void data_folder_pick(void);
void data_folder_keep_in_app(void);
/* Once a frame. */
FolderState data_folder_state(void);

#endif
