#ifndef FOUND_EXPEDITION_D3D_H
#define FOUND_EXPEDITION_D3D_H

#include <stdint.h>

/* Called by the hook on the game's Direct3D once `device` holds the address of
 * the semaphore the GPU reports its progress in, and before any command is sent. */
void d3d_semaphore_created(uint32_t device);

#endif
