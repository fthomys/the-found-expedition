#ifndef FE_VERSION_H
#define FE_VERSION_H

#include <stddef.h>

/* What this program is, for the title screen, the main menu and the log. */

extern const char version_project[];

/* "macOS arm64 - Germany - Metal - Build: 0b793c0 - 2026-12-20 00:30 UTC".
 * `renderer` is SDL's name of the graphics interface, or NULL. */
void version_build_line(const char *renderer, char *out, size_t size);

/* "0b793c0, Windows x86_64", for the launcher. */
void version_short_line(char *out, size_t size);

/* The commit this was built from, and when it was made, in seconds since 1970; 0 when
 * git was not there to ask. */
const char *version_revision(void);
long long version_committed(void);

/* "Vulkan" for SDL's "vulkan" and so on; NULL for NULL. */
const char *version_renderer_name(const char *driver);

/* The same grouped into two lines for the screen, with the separators the game's
 * font has: "The Found Expedition Recompilation Project  |  Build 0b793c0" and
 * "Germany  |  Metal  |  macOS arm64  |  20.12.2026 00:30 UTC". */
void version_credit_lines(const char *renderer, char *first, char *second, size_t size);

#endif
