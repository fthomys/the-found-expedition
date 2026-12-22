#ifndef FOUND_EXPEDITION_XBE_FORM_H
#define FOUND_EXPEDITION_XBE_FORM_H

#include <stddef.h>

/* The sha256 a default.xbe is known by in config/. Tools that copy a disc change the program in
 * known places; those are left out, so that an untouched one and theirs have the same. The
 * program itself stays as it is. */
void xbe_known_hash(const void *xbe, size_t size, char out[65]);

#endif
