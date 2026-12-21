#ifndef FOUND_EXPEDITION_CHECKPOINT_H
#define FOUND_EXPEDITION_CHECKPOINT_H

#include <stdbool.h>

/* The weights of an ESRGAN model from a PyTorch file into the file the upscaler reads.
 * PyTorch's is a zip without compression with a file of plain numbers for each tensor, by
 * turns the weights and the offsets of a layer, in the order in which the layers run. The
 * instructions beside them, which could be any program, are not looked at. */
bool checkpoint_convert(const char *from, const char *to);

#endif
