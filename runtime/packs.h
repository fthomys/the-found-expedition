#ifndef FOUND_EXPEDITION_PACKS_H
#define FOUND_EXPEDITION_PACKS_H

/* Which folder in "Texture packs" is drawn, for F9, the notebook and the launcher. The
 * choices are none, all together where there is more than one, and each by itself. The
 * setting `texture-packs` keeps the folder, not its place in the list. */

/* Looks which packs there are. The list then stays as it is until the next call. */
void packs_look(const char *user_folder);

/* 1 when there are no packs. */
int packs_choices(void);
/* The one that is set, and the one a value of the setting stands for. */
int packs_choice(void);
int packs_choice_of(int value);
/* Leaves the picture of 2004, which has no packs. */
void packs_choose(int choice);
/* The next one after what is drawn now, none after the last. Returns it. */
int packs_next(void);
/* The folder in UTF-8, NULL for none and for all together. */
const char *packs_name(int choice);

#endif
