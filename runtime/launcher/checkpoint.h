#ifndef FOUND_EXPEDITION_CHECKPOINT_H
#define FOUND_EXPEDITION_CHECKPOINT_H

#include <stdbool.h>

/* From PyTorch's file of an ESRGAN model, a zip without compression with the tensors in the order of
 * the layers, to the upscaler's. The instructions beside them could be any program and are not read. */
bool checkpoint_convert(const char *from, const char *to);

#endif
