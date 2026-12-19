#include "d3d.h"

#include <stdio.h>

#include "nv2a_backend.h"
#include "recomp_types.h"

void d3d_semaphore_created(uint32_t device)
{
    uint32_t semaphore = MEM32(device + 0x30);

    fprintf(stderr, "[D3D] device %08X, GPU semaphore at %08X\n", device, semaphore);
    nv2a_pb_set_semaphore_target(semaphore);
}
