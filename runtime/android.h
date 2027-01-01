#ifndef FOUND_EXPEDITION_ANDROID_H
#define FOUND_EXPEDITION_ANDROID_H

/* What the program asks of Android. The other side is in android/java: the launcher and the game are an activity
 * each, in a process each, and both run this program. */

#include <stdbool.h>
#include <stddef.h>

#include <SDL3/SDL_atomic.h>

/* An app has no terminal: what is printed goes to Android's log, and what the game prints to the log in the user
 * folder too, as the launcher sleeps meanwhile. */
void android_follow_output(const char *user_folder_of_game);
/* Hands the launcher the code the program ends with. On any thread, before the process is gone. */
void android_end(int code);

/* Whether another app is in front or the screen is off. The game is told at once (controls_away()): SDL lets its
 * window's thread rest then. */
void android_watch(void);
bool android_is_away(void);

/* What the camera covers at each side of the game's window, in its pixels. */
void android_cutout(int *left, int *top, int *right, int *bottom);

/* The folder of the app's programs, the only one it may start any from. */
const char *android_program_folder(void);
/* Puts what the translator reads where it has paths, and returns that folder. NULL when that failed. */
const char *android_unpack_translator(void);

/* Keeps the app at work behind another one and with the screen off, and shows this as a notification. */
void android_show_work(const char *title, const char *text, float done);
void android_end_work(void);

void android_start_game(const char *const *options);
/* True once, when the game is over. -1 is a crash, or Android ended it. */
bool android_game_ended(int *code);

/* Below what is recommended, a Snapdragon 8 Gen 2 with 12 GB. Other makers' processors are not judged. */
bool android_is_weak(void);

/* Android's page for the access to all files, and whether the player allowed it. */
bool android_has_access(void);
void android_ask_access(void);
void android_usual_folder(char *path, size_t room);
/* The version of the package. */
bool android_version(char *name, size_t room);
/* A file from the net, until it is there or `cancelled` is set. False with the reason when it did not come. */
bool android_fetch(const char *from, const char *to, const char *accept, SDL_AtomicInt *cancelled, char *why, size_t room);

/* The system's own page for a disc image or a saved game. The answer waits even when Android ended the launcher
 * meanwhile to have its memory. */
void android_pick_file(bool save);
bool android_file_picked(char *address, size_t room, bool *save);
void android_pick_folder(void);
/* True once, when the player is back. No path when nothing was chosen; `elsewhere` when it is not on this device. */
bool android_folder_picked(char *path, size_t room, bool *elsewhere);

#endif
