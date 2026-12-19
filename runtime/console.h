#ifndef FOUND_EXPEDITION_CONSOLE_H
#define FOUND_EXPEDITION_CONSOLE_H

/* The settings of the console the game runs on: TV standard and language.
 * The toolkit always reports an American console set to English, which the
 * European discs do not start on. */

/* Language names as --language takes them, or 0 for an unknown one. */
int console_language(const char *name);
void console_set_language(int language);

#endif
