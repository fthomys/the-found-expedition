#ifndef FOUND_EXPEDITION_UPDATE_H
#define FOUND_EXPEDITION_UPDATE_H

#include <stdbool.h>

/* Newer versions of the program, from the releases on GitHub. */

/* The values of SETTING_UPDATES. Without a choice the channel is the one the package
 * came from. */
typedef enum { UPDATES_AS_PACKAGE, UPDATES_OFF, UPDATES_STABLE, UPDATES_NIGHTLY } UpdateChannel;

typedef enum {
    UPDATE_NONE, UPDATE_LOOKING, UPDATE_OFFERED, UPDATE_LOADING, UPDATE_INSTALLING,
    UPDATE_RESTART,             /* the new version starts: end now */
    UPDATE_FAILED, UPDATE_CANCELLED
} UpdateState;

/* A package of the CI. A program built from the source never looks for another. */
bool update_packaged(void);
/* Started by RecompLauncher, which fetches new versions itself. */
bool update_by_recomplauncher(void);
UpdateChannel update_channel(void);

/* Removes what an update left behind. */
void update_tidy(const char *user_dir);
/* Asks GitHub in the background, unless updates are off. */
void update_look(const char *user_dir);
/* Once a frame: takes the result of the background's work. */
UpdateState update_state(void);

const char *update_version(void);
/* What went wrong, for the log and the page. */
const char *update_error(void);
/* From 0 to 1, and the megabytes of the download. */
float update_progress(int *done, int *all);

/* The new version gets the folders of this one. A package that cannot be replaced opens the
 * release's page instead, and on Android the browser fetches the app. */
void update_start(const char *home_dir, const char *user_dir);
void update_cancel(void);
/* Before the program ends: stops what runs and tidies up. */
void update_close(void);

#endif
