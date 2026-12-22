#include "streams.h"

#include <SDL3/SDL_mutex.h>

#include "library_host.h"

static SDL_Mutex *lock;

void streams_init(void)
{
    lock = SDL_CreateMutex();
}

void streams_call(uint32_t address)
{
    SDL_LockMutex(lock);
    library_original(address);
    SDL_UnlockMutex(lock);
}
