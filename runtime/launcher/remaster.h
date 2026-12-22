#ifndef FOUND_EXPEDITION_REMASTER_H
#define FOUND_EXPEDITION_REMASTER_H

#include <stdbool.h>

#include <SDL3/SDL_atomic.h>

/* Makes a texture pack from the disc's own textures, four times as large, with Real-ESRGAN and a model
 * of the player's choice, both downloaded. A test first tells whether the graphics card can do it. */

typedef struct {
    const char *name, *author, *license;
    bool commercial;            /* the license allows commercial use as well */
} RemasterModel;
enum { REMASTER_ULTRASHARP, REMASTER_HDCUBE, REMASTER_REMACRI, REMASTER_NOMOS, REMASTER_MODELS };
extern const RemasterModel remaster_models[REMASTER_MODELS];

/* The model that made the pack with this name, -1 for any other pack. */
int remaster_model_of(const char *pack);
/* Whether the model's pack is there and was begun with an older method. Quick. */
bool remaster_pack_is_older(int which, const char *user_dir);
/* How many textures of the disc its pack lacks, and has from an older method. Takes a moment, on any
 * thread; false when the disc cannot be read or `stop` is set. */
bool remaster_compare(int which, const char *user_dir, const char *game_dir, SDL_AtomicInt *stop, int *missing,
                      int *older);

typedef enum {
    REMASTER_IDLE,
    REMASTER_LOADING, REMASTER_UNPACKING, REMASTER_TESTING,
    REMASTER_READY,             /* tested, remaster_start() may come */
    REMASTER_WORKING,
    REMASTER_DONE, REMASTER_FAILED, REMASTER_CANCELLED
} RemasterState;

typedef enum {
    REMASTER_NO_SYSTEM,         /* there is no program for this one */
    REMASTER_NO_NET, REMASTER_DAMAGED, REMASTER_NOT_UNPACKED, REMASTER_NO_SPACE,
    REMASTER_NO_CARD,           /* none with Vulkan */
    REMASTER_SOFTWARE_CARD,     /* Vulkan is only played by the processor */
    REMASTER_TOO_SLOW, REMASTER_WRONG_PICTURE,
    REMASTER_ENDED,             /* the upscaler, before it was through */
    REMASTER_NO_DISC, REMASTER_NOT_WRITTEN
} RemasterProblem;

typedef struct {
    RemasterProblem problem;    /* with REMASTER_FAILED */
    char detail[400];           /* what exactly, for the log and the page */
    char card[128];             /* the graphics card, empty when there are several */
    int done, all;              /* megabytes, or textures */
    int seconds;                /* left, or all of them when ready; -1: not known yet */
} RemasterReport;

/* What has to be downloaded for it, in megabytes. */
int remaster_missing(int model, const char *user_dir);
/* The name of the pack's folder. */
const char *remaster_pack(int model);

/* Downloads what is missing, tests, and counts what is to be done. */
void remaster_test(int model, const char *user_dir, const char *game_dir);
/* The textures the pack does not have yet, so a stopped one goes on. */
void remaster_start(void);
void remaster_cancel(void);
/* Back to REMASTER_IDLE from an end. */
void remaster_forget(void);

/* Once a frame. */
RemasterState remaster_state(RemasterReport *report);
bool remaster_working(void);
/* Before the program ends. */
void remaster_close(void);

#endif
