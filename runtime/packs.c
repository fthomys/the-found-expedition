#include "packs.h"

#include <stdio.h>

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#include "gpu/texture_packs.h"
#include "settings.h"

enum { MOST = 32, NAME = 128 };

static struct {
    char names[MOST][NAME];
    int folders;
    int together;               /* there is something to draw together */
} found;

static SDL_EnumerationResult SDLCALL look_at(void *data, const char *folder, const char *name)
{
    int *loose = data;
    const size_t length = SDL_strlen(name);
    char path[1400];
    SDL_PathInfo info;

    snprintf(path, sizeof path, "%s%s", folder, name);
    if (!SDL_GetPathInfo(path, &info))
        return SDL_ENUM_CONTINUE;
    if (info.type != SDL_PATHTYPE_DIRECTORY) {
        *loose |= length > 4 && !SDL_strcasecmp(name + length - 4, ".png");
        return SDL_ENUM_CONTINUE;
    }
    if (found.folders == MOST || length >= NAME) {
        fprintf(stderr, "[TEXTURES] not in the list of packs: %s\n", name);
        return SDL_ENUM_CONTINUE;
    }
    SDL_strlcpy(found.names[found.folders++], name, NAME);
    return SDL_ENUM_CONTINUE;
}

static int by_name(const void *a, const void *b)
{
    return SDL_strcasecmp(a, b);
}

void packs_look(const char *user_folder)
{
    char folder[1200];
    int loose = 0;

    found.folders = 0;
    snprintf(folder, sizeof folder, "%s/Texture packs", user_folder);
    SDL_EnumerateDirectory(folder, look_at, &loose);
    SDL_qsort(found.names, (size_t)found.folders, sizeof *found.names, by_name);
    found.together = loose || found.folders > 1;
}

int packs_choices(void)
{
    return 1 + found.together + found.folders;
}

const char *packs_name(int choice)
{
    const int folder = choice - 1 - found.together;

    return folder >= 0 && folder < found.folders ? found.names[folder] : NULL;
}

int packs_choice_of(int value)
{
    if (value == TEXTURE_PACKS_ALL)
        return packs_choices() > 1;
    for (int i = 1; value && i < packs_choices(); i++)
        if (packs_name(i) && texture_pack_key(packs_name(i)) == value)
            return i;
    return 0;
}

int packs_choice(void)
{
    return packs_choice_of(setting(SETTING_TEXTURE_PACKS));
}

void packs_choose(int choice)
{
    if (choice < 0 || choice >= packs_choices() || packs_choices() == 1)
        return;
    setting_change(SETTING_TEXTURE_PACKS, !choice ? 0 : packs_name(choice) ? texture_pack_key(packs_name(choice))
                                          : TEXTURE_PACKS_ALL);
    setting_change(SETTING_ORIGINAL_PICTURE, 0);
}

int packs_next(void)
{
    const int now = setting(SETTING_ORIGINAL_PICTURE) ? 0 : packs_choice();
    const int next = (now + 1) % packs_choices();

    packs_choose(next);
    return next;
}
