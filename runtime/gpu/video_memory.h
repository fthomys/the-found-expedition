#ifndef FE_GPU_VIDEO_MEMORY_H
#define FE_GPU_VIDEO_MEMORY_H

#include <stdint.h>

/* The bytes this program has on the graphics card now, 0 where the system does not say:
 * SDL has no question for it, and only Windows' answer is asked for so far. One thread. */
uint64_t video_memory_used(void);

#endif
