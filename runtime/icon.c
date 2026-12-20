#include "icon.h"

#include <stdio.h>

#include <SDL3/SDL.h>

#include "icons.h"

static void set(SDL_Window *window, const IconFile *files, int count)
{
    SDL_Surface *icon = NULL;

    /* The system picks the size that fits each place. */
    for (int i = 0; i < count; i++) {
        SDL_Surface *picture = SDL_LoadPNG_IO(SDL_IOFromConstMem(files[i].data, files[i].size), true);

        if (!picture)
            continue;
        if (icon) {
            SDL_AddSurfaceAlternateImage(icon, picture);
            SDL_DestroySurface(picture);
        } else {
            icon = picture;
        }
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
