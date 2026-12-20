#ifndef FE_VERSION_H
#define FE_VERSION_H

#include <stddef.h>

/* What this program is, for the title screen, the main menu and the log. */

extern const char version_project[];

/* "macOS arm64 - Germany - Metal - Build: 0b793c0 - 2026-12-20 00:30 UTC".
 * `renderer` is SDL's name of the graphics interface, or NULL. */
void version_build_line(const char *renderer, char *out, size_t size);

#endif
