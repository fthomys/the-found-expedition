#include "icon.h"

#include <stdio.h>

#include <SDL3/SDL.h>

#include "icons.h"

/* One picture is enough: Windows and X11 take no second one, and a Mac draws them all in the
 * size of the first. */
static void set(SDL_Window *window, const IconFile *files, int count)
{
    SDL_Surface *icon = NULL;
#ifdef _WIN32
    const float wanted = 32 * SDL_GetWindowDisplayScale(window);    /* the task bar's size */
#else
    const float wanted = 256;
#endif

    for (int i = 0; i < count && (!icon || (float)icon->w < wanted); i++) {
        SDL_DestroySurface(icon);
        icon = SDL_LoadPNG_IO(SDL_IOFromConstMem(files[i].data, files[i].size), true);
    }
    if (!icon || !SDL_SetWindowIcon(window, icon))
        fprintf(stderr, "[WINDOW] no icon: %s\n", SDL_GetError());
    SDL_DestroySurface(icon);
}

void icon_launcher(SDL_Window *window)
{
    set(window, launcher_icons, SDL_arraysize(launcher_icons));
}

void icon_game(SDL_Window *window)
{
#ifdef _WIN32
    /* With the launcher's name the task bar would show the launcher's icon when it is pinned. */
    extern __declspec(dllimport) long __stdcall SetCurrentProcessExplicitAppUserModelID(const wchar_t *);
    SetCurrentProcessExplicitAppUserModelID(L"TheFoundExpedition.Game");
#endif
    set(window, game_icons, SDL_arraysize(game_icons));
}
