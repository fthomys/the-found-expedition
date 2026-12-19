#ifndef FOUND_EXPEDITION_MANUAL_H
#define FOUND_EXPEDITION_MANUAL_H

#include <stddef.h>
#include <stdint.h>

#include "recomp_types.h"

/* Hand-written replacements for guest functions, looked up before the generated
 * dispatch table. One file per version, because the addresses differ. */
recomp_func_t recomp_lookup_manual(uint32_t va);

#endif
