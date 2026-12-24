#include "menu.h"

#include <stdio.h>
#include <string.h>

#include "disc.h"
#include "game_text.h"
#include "keys.h"
#include "log.h"
#include "packs.h"
#include "recomp_types.h"
#include "settings.h"
#include "window.h"
#include "xbox_memory_layout.h"

/* Records of the game's data set `ui`, see docs/game-notes/menus.md. */
enum {
    SET_TYPES = 0x14,           /* a data set's pointer to its types: */
    TYPES_COUNT = 0x04, TYPES_ROWS = 0x08,
    ROW_NAME = 0x00, ROW_RECORDS = 0x04, ROW_NAMES = 0x08, ROW_COUNT = 0x0C, ROW_BYTES = 0x10,
    ROW_SIZE = 0x14,

    PAGE_PICTURE = 0x38, PAGE_ITEMS = 0x3C, PAGE_SIZE = 0x48,
    ITEM_TEXT = 2, ITEM_CHOICE = 4, ITEM_SIZE = 0x0C,

    TEXT_X = 0x00, TEXT_Y = 0x08, TEXT_COMMAND = 0x0C, TEXT_LINK_KIND = 0x14, TEXT_LINK = 0x18,
    TEXT_CAPTION = 0x20,
    TEXT_HEIGHT = 0x2C, TEXT_SIZE = 0x4C,
    CHOICE_VALUE_X = 0x00, CHOICE_LIST = 0x18, CHOICE_DEFAULT = 0x1C, CHOICE_X = 0x24, CHOICE_Y = 0x2C,
    CHOICE_CAPTION = 0x44, CHOICE_HEIGHT = 0x48, CHOICE_SIZE = 0x68,

    /* A choice on a page that is shown. */
    SHOWN_RECORD = 0x110, SHOWN_VALUE = 0x118,

    DIALOG_ANSWERS = 0x0C, DIALOG_TEXT = 0x10, DIALOG_SIZE = 0x14,
    ANSWER_TEXT = 0x00, ANSWER_COMMAND = 0x04, ANSWER_SIZE = 0x08,

    LINK_TO_PAGE = 1, LINK_TO_DIALOG = 7,
    COMMAND_CANCEL = 100, COMMAND_OPEN = 101, COMMAND_ASK = 115,
    COMMAND_EXIT = 0x1000,      /* ours, the game ignores what it does not know */

    MEMORY = 0x8000,

    /* The first entries of the game's menu colours are its dark ink. */
    INK_COLOURS = 3, COLOUR_SIZE = 16, COLOUR_ALPHA = 12
};

#define PREFIX "fe."
#define PAGE_OURS PREFIX "pages"
#define DIALOG_EXIT PREFIX "exit"
/* A choice's value is called 4, its kind, then its name and this. */
#define VALUE_PREFIX "4" PREFIX
#define VALUE_END "AdjustableValue"

enum { MOST_VALUES = 9 };

enum {
    PAGE_OF_PICTURE, PAGE_OF_DISPLAY, PAGE_OF_GRAPHICS, PAGE_OF_EFFECTS, PAGE_OF_SOUND, PAGE_OF_CONTROLS,
    PAGE_OF_GAME, PAGE_OF_CHEATS, PAGE_OF_SYSTEM, PAGES
};
/* A page is reached from the one above it, or from ours that the options open. */
enum { START = -1 };
static const struct { const char *name, *caption[LANGUAGES]; int above; } pages[PAGES] = {
    [PAGE_OF_PICTURE] = { PREFIX "page.picture", { "PICTURE", "BILD", "IMAGE" }, START },
    [PAGE_OF_DISPLAY] = { PREFIX "page.display", { "DISPLAY", "ANZEIGE", "AFFICHAGE" }, PAGE_OF_PICTURE },
    [PAGE_OF_GRAPHICS] = { PREFIX "page.graphics", { "GRAPHICS", "GRAFIK", "GRAPHISMES" }, PAGE_OF_PICTURE },
    [PAGE_OF_EFFECTS] = { PREFIX "page.effects", { "EFFECTS", "EFFEKTE", "EFFETS" }, PAGE_OF_PICTURE },
    [PAGE_OF_SOUND] = { PREFIX "page.sound", { "SOUND", "TON", "SON" }, START },
    [PAGE_OF_CONTROLS] = { PREFIX "page.controls", { "CONTROLS", "STEUERUNG", "COMMANDES" }, START },
    [PAGE_OF_GAME] = { PREFIX "page.game", { "GAMEPLAY", "SPIEL", "JEU" }, START },
    [PAGE_OF_CHEATS] = { PREFIX "page.cheats", { "CHEATS", "CHEATS", "TRICHES" }, START },
    [PAGE_OF_SYSTEM] = { PREFIX "page.system", { "SYSTEM", "SYSTEM", "SYSTEME" }, START },
};

typedef struct {
    int page;
    const char *name;
    SettingId setting;          /* SETTINGS for the stage of the picture, SETTING_KEYS for the set of keys */
    const char *caption[LANGUAGES];     /* Latin-1 */
    int count;
    int values[MOST_VALUES];
    const char *labels[LANGUAGES][MOST_VALUES];
} Choice;

static const Choice choices[] = {
    { PAGE_OF_DISPLAY, PREFIX "fullscreen", SETTING_FULLSCREEN,
      { "Display Mode", "Anzeigemodus", "Mode d'affichage" }, 3,
      { DISPLAY_WINDOW, DISPLAY_BORDERLESS, DISPLAY_FULLSCREEN },
      { { "Window", "Borderless", "Full Screen" }, { "Fenster", "Randlos", "Vollbild" },
        { "Fen\xEAtre", "Sans bordure", "Plein \xE9" "cran" } } },
    { PAGE_OF_DISPLAY, PREFIX "frame-rate", SETTING_FRAME_RATE, { "Frame Rate", "Bildrate", "Images/s" }, 6,
      { 0, 60, 120, 144, 240, FRAME_RATE_UNLIMITED },
      { { "Original", "60", "120", "144", "240", "Unlimited" },
        { "Original", "60", "120", "144", "240", "Unbegrenzt" },
        { "Original", "60", "120", "144", "240", "Illimit\xE9" } } },
    { PAGE_OF_DISPLAY, PREFIX "vsync", SETTING_VSYNC, { "VSync", "VSync", "VSync" }, 2, { 0, 1 },
      { { "Off", "On" }, { "Aus", "An" },
        { "Non", "Oui" } } },
    { PAGE_OF_DISPLAY, PREFIX "widescreen", SETTING_WIDESCREEN,
      { "Widescreen", "Breitbild", "Ecran large" }, 2, { 0, 1 },
      { { "Off", "On" }, { "Aus", "An" },
        { "Non", "Oui" } } },
    { PAGE_OF_DISPLAY, PREFIX "show-frame-rate", SETTING_SHOW_FRAME_RATE,
      { "Show Frame Rate", "Bildrate zeigen", "Voir images/s" }, 2,
      { 0, 1 }, { { "Off", "On" }, { "Aus", "An" },
        { "Non", "Oui" } } },
    { PAGE_OF_GRAPHICS, PREFIX "picture", SETTINGS, { "Picture", "Bild", "Image" }, 4,
      { PICTURE_2004, PICTURE_GOOD, PICTURE_BEST, PICTURE_OWN },
      { { "Original", "Good", "Best", "Custom" },
        { "Original", "Sch\xF6n", "Maximal", "Eigenes" },
        { "Originale", "Belle", "Maximale", "Perso" } } },
    { PAGE_OF_GRAPHICS, PREFIX "render-scale", SETTING_RENDER_SCALE,
      { "Resolution", "Aufl\xF6sung", "R\xE9solution" }, 8,
      { 0, 1, 2, 3, 4, 5, 6, 8 },
      { { "Screen", "480", "960", "1440", "1920", "2400", "2880", "3840" },
        { "Bildschirm", "480", "960", "1440", "1920", "2400", "2880", "3840" },
        { "Ecran", "480", "960", "1440", "1920", "2400", "2880", "3840" } } },
    { PAGE_OF_GRAPHICS, PREFIX "anti-aliasing", SETTING_ANTI_ALIASING,
      { "Smooth Edges", "Glatte Kanten", "Bords lisses" }, 4,
      { 1, 2, 4, 8 },
      { { "Off", "2x", "4x", "8x" }, { "Aus", "2x", "4x", "8x" },
        { "Non", "2x", "4x", "8x" } } },
    { PAGE_OF_GRAPHICS, PREFIX "anisotropy", SETTING_ANISOTROPY,
      { "Sharp Textures", "Scharfe Texturen", "Textures nettes" }, 5,
      { 1, 2, 4, 8, 16 },
      { { "Off", "2x", "4x", "8x", "16x" }, { "Aus", "2x", "4x", "8x", "16x" },
        { "Non", "2x", "4x", "8x", "16x" } } },
    { PAGE_OF_GRAPHICS, PREFIX "detail", SETTING_DETAIL,
      { "Distant Detail", "Ferne Details", "D\xE9tails au loin" }, 3, { 0, 1, 2 },
      { { "Normal", "More", "Most" }, { "Normal", "Mehr", "Maximal" },
        { "Normal", "Plus", "Maximum" } } },
    { PAGE_OF_GRAPHICS, PREFIX "texture-packs", SETTING_TEXTURE_PACKS,
      { "Texture Packs", "Texturpakete", "Packs de textures" }, 3,
      { 0 }, { { "Off", "All", "None" }, { "Aus", "Alle", "Keine" },
        { "Non", "Tous", "Aucun" } } },     /* and the packs, see label() */
    { PAGE_OF_EFFECTS, PREFIX "sharpen", SETTING_SHARPEN,
      { "Sharpening", "Sch\xE4rfe", "Nettet\xE9" }, 3, { 0, 1, 2 },
      { { "Off", "Light", "Strong" }, { "Aus", "Leicht", "Stark" },
        { "Non", "L\xE9g\xE8re", "Forte" } } },
    { PAGE_OF_EFFECTS, PREFIX "bloom", SETTING_BLOOM, { "Bloom", "Bloom", "Halo" }, 3, { 0, 1, 2 },
      { { "Off", "Soft", "Strong" }, { "Aus", "Sanft", "Stark" },
        { "Non", "Doux", "Fort" } } },
    { PAGE_OF_EFFECTS, PREFIX "colors", SETTING_COLORS, { "Colors", "Farben", "Couleurs" }, 3, { 0, 1, 2 },
      { { "Normal", "Richer", "Vivid" }, { "Normal", "Kr\xE4" "ftiger", "Lebhaft" },
        { "Normales", "Riches", "Vives" } } },
    { PAGE_OF_SOUND, PREFIX "sound-mode", SETTING_SOUND_MODE, { "Sound Mode", "Tonmodus", "Mode sonore" }, 5,
      { SOUND_AUTOMATIC, SOUND_STEREO, SOUND_SURROUND, SOUND_PRO_LOGIC, SOUND_MONO },
      { { "Automatic", "Stereo", "Surround 5.1", "Pro Logic II", "Mono" },
        { "Automatisch", "Stereo", "Surround 5.1", "Pro Logic II", "Mono" },
        { "Automatique", "St\xE9r\xE9o", "Surround 5.1", "Pro Logic II", "Mono" } } },
    { PAGE_OF_SOUND, PREFIX "reverb", SETTING_REVERB, { "Reverb", "Hall", "R\xE9verb\xE9ration" }, 3, { 0, 1, 2 },
      { { "Off", "Of the Place", "Strong" }, { "Aus", "Wie der Ort", "Stark" },
        { "Non", "Selon le lieu", "Forte" } } },
    { PAGE_OF_CONTROLS, PREFIX "keys", SETTING_KEYS, { "Keyboard", "Tastatur", "Clavier" }, 3,
      { KEYS_OURS, KEYS_2004, KEYS_OWN },
      { { "Found Expedition", "PC 2004", "Custom" }, { "Found Expedition", "PC 2004", "Eigene" },
        { "Found Expedition", "PC 2004", "Perso" } } },
    { PAGE_OF_CONTROLS, PREFIX "mouse-camera", SETTING_MOUSE_CAMERA,
      { "Mouse Camera", "Mauskamera", "Cam\xE9ra \xE0 la souris" }, 2, { 0, 1 },
      { { "Off", "On" }, { "Aus", "An" },
        { "Non", "Oui" } } },
    { PAGE_OF_CONTROLS, PREFIX "mouse-speed", SETTING_MOUSE_SPEED, { "Mouse Speed", "Maustempo", "Vitesse souris" }, 8,
      { 25, 50, 75, 100, 125, 150, 200, 300 },
      { { "25", "50", "75", "100", "125", "150", "200", "300" },
        { "25", "50", "75", "100", "125", "150", "200", "300" },
        { "25", "50", "75", "100", "125", "150", "200", "300" } } },
    { PAGE_OF_CONTROLS, PREFIX "mouse-invert", SETTING_MOUSE_INVERT,
      { "Mouse Up/Down", "Maus hoch/runter", "Souris haut/bas" }, 2, { 0, 1 },
      { { "Normal", "Reversed" }, { "Normal", "Umgekehrt" },
        { "Normal", "Invers\xE9" } } },
    { PAGE_OF_CONTROLS, PREFIX "button-pictures", SETTING_BUTTON_PICTURES, { "Buttons", "Tastenbilder", "Boutons" }, 6,
      { 0, 1, 2, 3, 4, 5 },
      { { "Controller", "Original", "Xbox", "PlayStation", "Switch", "GameCube" },
        { "Controller", "Original", "Xbox", "PlayStation", "Switch", "GameCube" },
        { "Manette", "Original", "Xbox", "PlayStation", "Switch", "GameCube" } } },
    { PAGE_OF_CONTROLS, PREFIX "quick-turn", SETTING_QUICK_TURN,
      { "Turning Round", "Umdrehen", "Demi-tour" }, 2, { 0, 1 },
      { { "Original", "At Once" }, { "Original", "Sofort" },
        { "Original", "Imm\xE9" "diat" } } },
    { PAGE_OF_GAME, PREFIX "run-speed", SETTING_RUN_SPEED, { "Running", "Laufen", "Course" }, 3, { 0, 1, 2 },
      { { "Normal", "Faster", "Much Faster" }, { "Normal", "Schneller", "Viel schneller" },
        { "Normale", "Plus rapide", "Tr\xE8s rapide" } } },
    { PAGE_OF_GAME, PREFIX "jump-height", SETTING_JUMP_HEIGHT, { "Jumping", "Springen", "Saut" }, 3, { 0, 1, 2 },
      { { "Normal", "Higher", "Much Higher" }, { "Normal", "H\xF6her", "Viel h\xF6her" },
        { "Normal", "Plus haut", "Tr\xE8s haut" } } },
    { PAGE_OF_GAME, PREFIX "fall-damage", SETTING_FALL_DAMAGE,
      { "Falling Damage", "Fallschaden", "D\xE9g\xE2ts de chute" }, 3,
      { 0, 1, 2 }, { { "Normal", "Less", "None" }, { "Normal", "Weniger", "Keiner" },
        { "Normaux", "R\xE9" "duits", "Aucun" } } },
    { PAGE_OF_GAME, PREFIX "camera-distance", SETTING_CAMERA_DISTANCE, { "Camera", "Kamera", "Cam\xE9ra" }, 3,
      { 0, 1, 2 }, { { "Normal", "Farther", "Much Farther" }, { "Normal", "Weiter weg", "Viel weiter weg" },
        { "Normale", "Plus loin", "Tr\xE8s loin" } } },
    { PAGE_OF_GAME, PREFIX "camera-return", SETTING_CAMERA_RETURN,
      { "Camera Returns", "Kamera zur\xFC" "ck", "Retour cam\xE9ra" }, 6, { 0, 1, 2, 3, 5, 10 },
      { { "Never", "After 1 s", "After 2 s", "After 3 s", "After 5 s", "After 10 s" },
        { "Nie", "Nach 1 s", "Nach 2 s", "Nach 3 s", "Nach 5 s", "Nach 10 s" },
        { "Jamais", "Apr\xE8s 1 s", "Apr\xE8s 2 s", "Apr\xE8s 3 s", "Apr\xE8s 5 s", "Apr\xE8s 10 s" } } },
    { PAGE_OF_CHEATS, PREFIX "cheat-outfit", SETTING_CHEAT_OUTFIT,
      { "Outfit", "Kleidung", "Tenue" }, 4, { 0, 1, 2, 3 },
      { { "Off", "Nicole", "Native", "Retro Harry" }, { "Aus", "Nicole", "Ureinwohner", "Retro-Harry" },
        { "Non", "Nicole", "Indig\xE8ne", "Harry r\xE9tro" } } },
    { PAGE_OF_CHEATS, PREFIX "cheat-speed", SETTING_CHEAT_SPEED, { "Game Speed", "Spieltempo", "Vitesse du jeu" }, 4,
      { 0, 1, 2, 3 }, { { "Off", "Slow", "Very Slow", "Fast" }, { "Aus", "Langsam", "Sehr langsam", "Schnell" },
        { "Non", "Lente", "Tr\xE8s lente", "Rapide" } } },
    { PAGE_OF_CHEATS, PREFIX "cheat-canteen", SETTING_CHEAT_CANTEEN,
      { "Canteen", "Feldflasche", "Gourde" }, 2, { 0, 1 },
      { { "Off", "Bottomless" }, { "Aus", "Unersch\xF6pflich" },
        { "Non", "In\xE9puisable" } } },
    { PAGE_OF_CHEATS, PREFIX "cheat-hyperpunch", SETTING_CHEAT_HYPERPUNCH,
      { "Hyperpunch", "Hyperschlag", "Hypercoup" }, 2,
      { 0, 1 }, { { "Off", "On" }, { "Aus", "An" },
        { "Non", "Oui" } } },
    { PAGE_OF_CHEATS, PREFIX "cheat-stink-bombs", SETTING_CHEAT_STINK_BOMBS,
      { "Stink Bombs", "Stinkbomben", "Boules puantes" }, 2,
      { 0, 1 }, { { "Off", "On" }, { "Aus", "An" },
        { "Non", "Oui" } } },
    { PAGE_OF_CHEATS, PREFIX "cheat-atari", SETTING_CHEAT_ATARI,
      { "Atari Games", "Atari-Spiele", "Jeux Atari" }, 2, { 0, 1 },
      { { "Off", "Unlocked" }, { "Aus", "Freigeschaltet" },
        { "Non", "D\xE9" "bloqu\xE9s" } } },
    { PAGE_OF_SYSTEM, PREFIX "quick-start", SETTING_QUICK_START, { "Start", "Start", "D\xE9marrage" }, 2, { 0, 1 },
      { { "Full", "Quick" }, { "Komplett", "Schnell" },
        { "Complet", "Rapide" } } },
    { PAGE_OF_SYSTEM, PREFIX "write-textures", SETTING_WRITE_TEXTURES,
      { "Save Textures", "Texturen speichern", "Sauver textures" },
      2, { 0, 1 }, { { "Off", "On" }, { "Aus", "An" },
        { "Non", "Oui" } } },
    { PAGE_OF_SYSTEM, PREFIX "log-level", SETTING_LOG_LEVEL, { "Log Level", "Loglevel", "Niveau du journal" }, 5,
      { LOG_TRACE, LOG_DEBUG, LOG_INFO, LOG_WARN, LOG_ERROR },
      { { "Trace", "Debug", "Info", "Warn", "Error" }, { "Trace", "Debug", "Info", "Warn", "Error" },
        { "Trace", "Debug", "Info", "Warn", "Error" } } },
};
enum { CHOICES = sizeof choices / sizeof choices[0] };

/* What the game's own pages get, where their drawings leave room. */
enum { PAGE_MAIN, PAGE_OPTIONS, GAME_PAGES };
static const char *const game_pages[GAME_PAGES] = { "FrontEndMain", "PauseOptions" };

static const struct {
    const char *name, *caption[LANGUAGES];
    int command, link_kind;
    const char *link;
    struct { float x, y, height; } at[GAME_PAGES];      /* no height: not on this page */
    /* The cursor goes through the items in their order: after this one of the
     * game's, first for "", or at the end. */
    const char *after[GAME_PAGES];
} entries[] = {
    { PREFIX "exit", { "EXIT GAME", "SPIEL BEENDEN", "QUITTER LE JEU" },
      COMMAND_ASK, LINK_TO_DIALOG, DIALOG_EXIT, { { 0.27f, 0.49f, 15.0f } }, { "front.main.load" } },
    { PREFIX "open", { "FOUND EXPEDITION", "FOUND EXPEDITION", "FOUND EXPEDITION" },
      COMMAND_OPEN, LINK_TO_PAGE, PAGE_OURS, { [PAGE_OPTIONS] = { 0.305f, 0.2f, 12.0f } },
      { [PAGE_OPTIONS] = "" } },
};
enum { ENTRIES = sizeof entries / sizeof entries[0] };

/* The game's choices that move down to make room for ours above them, as far as the
 * drawings beside their values let them. Each is on this one page only. */
static const struct { const char *name; float down; } moved[] = {
    { "options.hidehints", 0.045f }, { "video.hidehud", 0.04f }
};
enum { MOVED = sizeof moved / sizeof moved[0] };

/* Our entries take their look from the credits. */
#define CREDITS "front.credits"

/* A page of the notebook has room for six rows above the game's "Default Values".
 * A longer one is shown in parts of five, each with a row to the next part. */
enum { ROWS = 6, PARTS = 3, PART_NAME = 48 };
static const char *const next_part[LANGUAGES] = { "More", "Weiter", "Suite" };
static char part_names[PAGES][PARTS][PART_NAME], next_names[PAGES][PARTS][PART_NAME];

/* Where our records are in the game's memory. */
static struct {
    uint32_t memory, used;
    uint32_t types;             /* what they were made from */
    uint32_t game_page[GAME_PAGES], entry[GAME_PAGES][ENTRIES];
    uint32_t start, page[PAGES][PARTS], link[PAGES], next[PAGES][PARTS];
    uint32_t exit_dialog;
    uint32_t moved[MOVED];
    uint32_t choice[CHOICES];
    int open;                   /* the game's page that was looked up last */
    int with_controller;        /* the page looked up last is the one with a drawing of a controller */
} ours;
static uint32_t shown[CHOICES]; /* objects on the page */

static uint32_t entry_of(const Choice *choice, int value)
{
    for (int i = 0; i < choice->count; i++)
        if (choice->values[i] >= value)
            return (uint32_t)i;
    return (uint32_t)choice->count - 1;
}

/* The packs a player has are not known here, so their choices come from packs.h. */
static uint32_t entries_of(const Choice *choice)
{
    return (uint32_t)(choice->setting == SETTING_TEXTURE_PACKS ? packs_choices() : choice->count);
}

static uint32_t entry_for(const Choice *choice, int value)
{
    return choice->setting == SETTING_TEXTURE_PACKS ? (uint32_t)packs_choice_of(value) : entry_of(choice, value);
}

/* What is set now, as the choice's values have it. */
static int current(const Choice *choice)
{
    return choice->setting == SETTINGS ? (int)picture_stage() : choice->setting == SETTING_KEYS ? (int)key_set()
           : setting(choice->setting);
}

static int standard(const Choice *choice)
{
    return choice->setting == SETTINGS ? (int)PICTURE_GOOD : choice->setting == SETTING_KEYS ? (int)KEYS_OURS
           : setting_default(choice->setting);
}

static int language(void)
{
    return disc->language;
}

static const char *text_at(uint32_t address)
{
    return (const char *)XBOX_PTR(address);
}

static int same(uint32_t address, const char *text)
{
    return address && !strcmp(text_at(address), text);
}

static uint32_t find(uint32_t row, const char *name)
{
    int low = 0, high;
    uint32_t names, size;

    if (!row || !(names = MEM32(row + ROW_NAMES)))
        return 0;
    high = (int)MEM32(row + ROW_COUNT) - 1;
    size = MEM32(row + ROW_BYTES) ? MEM32(row + ROW_BYTES) : 1;
    while (low <= high) {
        const int middle = (low + high) / 2;
        const int order = strcmp(name, text_at(MEM32(names + 4 * middle)));

        if (!order)
            return MEM32(row + ROW_RECORDS) + size * middle;
        if (order > 0)
            low = middle + 1;
        else
            high = middle - 1;
    }
    return 0;
}

static uint32_t find_in(uint32_t types, const char *type, const char *name)
{
    const uint32_t count = MEM32(types + TYPES_COUNT);

    for (uint32_t i = 0; i < count; i++) {
        const uint32_t row = types + TYPES_ROWS + ROW_SIZE * i;

        if (same(MEM32(row + ROW_NAME), type))
            return find(row, name);
    }
    return 0;
}

static uint32_t take(uint32_t size)
{
    const uint32_t at = ours.memory + ours.used;

    ours.used += (size + 15) & ~15u;
    if (ours.used > MEMORY) {
        fprintf(stderr, "[MENU] more than %d bytes of pages\n", MEMORY);
        ours.used = 0;
    }
    memset((void *)XBOX_PTR(at), 0, size);
    return at;
}

static uint32_t copy_of(uint32_t record, uint32_t size)
{
    const uint32_t at = take(size);

    memcpy((void *)XBOX_PTR(at), (const void *)XBOX_PTR(record), size);
    return at;
}

static uint32_t write_name(const char *name)
{
    const uint32_t at = take((uint32_t)strlen(name) + 1);

    strcpy((char *)XBOX_PTR(at), name);
    return at;
}

/* The game's texts are UTF-16, and reached through one more pointer. */
static uint32_t write_text(const char *text)
{
    const uint32_t length = (uint32_t)strlen(text), at = take(4 + 2 * (length + 1));

    MEM32(at) = at + 4;
    for (uint32_t i = 0; i < length; i++)
        MEM16(at + 4 + 2 * i) = (uint8_t)text[i];
    return at;
}

/* Lists have their length in front. */
static uint32_t write_list(uint32_t count, uint32_t bytes)
{
    const uint32_t at = take(4 + count * bytes);

    MEM32(at) = count;
    return at + 4;
}

static void write_item(uint32_t at, uint32_t kind, const char *name)
{
    MEM32(at) = kind;
    MEM32(at + 4) = write_name(name);
    MEM32(at + 8) = 0;
}

static const char *label(const Choice *choice, uint32_t entry)
{
    enum { FITS = 18 };         /* letters beside the arrows */
    static char name[FITS + 1];
    const char *const *words = choice->labels[language()];

    if (choice->setting != SETTING_TEXTURE_PACKS)
        return words[entry];
    if (packs_choices() == 1)
        return words[2];
    if (!packs_name((int)entry))
        return words[entry];
    game_text_letters(name, sizeof name, packs_name((int)entry));
    return name;
}

static void write_choice(int i, float y, uint32_t like)
{
    const Choice *choice = &choices[i];
    const uint32_t record = copy_of(like, CHOICE_SIZE);
    const uint32_t entries = entries_of(choice), list = write_list(entries, 4);

    for (uint32_t j = 0; j < entries; j++)
        MEM32(list + 4 * j) = write_text(label(choice, j));
    MEMF(record + CHOICE_X) = 0.21f;
    MEMF(record + CHOICE_Y) = y;
    MEMF(record + CHOICE_VALUE_X) = 0.49f;
    /* The game's own "Default Values" takes it from here. */
    MEM32(record + CHOICE_DEFAULT) = entry_for(choice, standard(choice));
    MEM32(record + CHOICE_LIST) = list;
    MEM32(record + CHOICE_CAPTION) = write_text(choice->caption[language()]);
    ours.choice[i] = record;
}

static uint32_t write_link(uint32_t like, float y, const char *caption, int command, int kind,
                           const char *link)
{
    const uint32_t record = copy_of(like, TEXT_SIZE);

    MEMF(record + TEXT_Y) = y;
    MEM32(record + TEXT_COMMAND) = (uint32_t)command;
    MEM32(record + TEXT_LINK_KIND) = (uint32_t)kind;
    MEM32(record + TEXT_LINK) = write_name(link);
    MEM32(record + TEXT_CAPTION) = write_text(caption);
    return record;
}

static void write_entry(int page, int i, uint32_t like, uint32_t item)
{
    const uint32_t record = write_link(like, entries[i].at[page].y, entries[i].caption[language()],
                                       entries[i].command, entries[i].link_kind, entries[i].link);

    MEMF(record + TEXT_X) = entries[i].at[page].x;
    MEMF(record + TEXT_HEIGHT) = entries[i].at[page].height;
    ours.entry[page][i] = record;
    write_item(item, ITEM_TEXT, entries[i].name);
}

/* Whether entry i follows the game's item whose name is at `name`, 0: whether it comes first. */
static int follows(int page, int i, uint32_t name)
{
    const char *after = entries[i].after[page];

    return entries[i].at[page].height > 0 && after && (name ? same(name, after) : !*after);
}

/* One of the game's pages with our entries among its own. */
static void write_game_page(int page, uint32_t theirs, uint32_t like)
{
    const uint32_t before = MEM32(theirs + PAGE_ITEMS), count = MEM32(before - 4);
    uint32_t items, used = count;
    int written[ENTRIES] = { 0 };

    for (int i = 0; i < ENTRIES; i++)
        used += entries[i].at[page].height > 0;
    items = write_list(used, ITEM_SIZE);
    used = 0;
    for (int i = 0; i < ENTRIES; i++)
        if (follows(page, i, 0)) {
            write_entry(page, i, like, items + used++ * ITEM_SIZE);
            written[i] = 1;
        }
    for (uint32_t j = 0; j < count; j++) {
        const uint32_t theirs_item = before + j * ITEM_SIZE;

        memcpy((void *)XBOX_PTR(items + used++ * ITEM_SIZE), (const void *)XBOX_PTR(theirs_item),
               ITEM_SIZE);
        for (int i = 0; i < ENTRIES; i++)
            if (follows(page, i, MEM32(theirs_item + 4))) {
                write_entry(page, i, like, items + used++ * ITEM_SIZE);
                written[i] = 1;
            }
    }
    for (int i = 0; i < ENTRIES; i++)
        if (entries[i].at[page].height > 0 && !written[i])
            write_entry(page, i, like, items + used++ * ITEM_SIZE);
    ours.game_page[page] = copy_of(theirs, PAGE_SIZE);
    MEM32(ours.game_page[page] + PAGE_ITEMS) = items;
}

static uint32_t write_page(uint32_t like, uint32_t picture, uint32_t items)
{
    const uint32_t page = copy_of(like, PAGE_SIZE);

    MEM32(page + PAGE_PICTURE) = picture;
    MEM32(page + PAGE_ITEMS) = items;
    return page;
}

static void write_choices(int page, uint32_t options, uint32_t paper, uint32_t like, uint32_t text)
{
    int mine[CHOICES], count = 0, each, parts;

    for (int i = 0; i < CHOICES; i++)
        if (choices[i].page == page)
            mine[count++] = i;
    each = count > ROWS ? ROWS - 1 : ROWS;
    parts = count ? (count + each - 1) / each : 1;
    if (parts > PARTS) {
        fprintf(stderr, "[MENU] page %s has more rows than %d parts hold\n", pages[page].name, PARTS);
        parts = PARTS;
    }
    for (int part = 0; part < parts; part++) {
        const int first = part * each, last = first + each < count ? first + each : count;
        const int more = part + 1 < parts;
        const uint32_t items = write_list((uint32_t)(last - first + more + 1), ITEM_SIZE);
        uint32_t used = 0;

        for (int k = first; k < last; k++) {
            write_choice(mine[k], 0.24f + 0.085f * (float)used, like);
            write_item(items + used++ * ITEM_SIZE, ITEM_CHOICE, choices[mine[k]].name);
        }
        if (more) {
            snprintf(part_names[page][part + 1], PART_NAME, "%s.%d", pages[page].name, part + 2);
            snprintf(next_names[page][part], PART_NAME, "%s.next%d", pages[page].name, part + 2);
            ours.next[page][part] = write_link(text, 0.24f + 0.085f * (float)used, next_part[language()],
                                               COMMAND_OPEN, LINK_TO_PAGE, part_names[page][part + 1]);
            write_item(items + used++ * ITEM_SIZE, ITEM_TEXT, next_names[page][part]);
        }
        write_item(items + used * ITEM_SIZE, ITEM_TEXT, "options.default");
        ours.page[page][part] = write_page(options, paper, items);
    }
}

static int has_pages_below(int page)
{
    for (int i = 0; i < PAGES; i++)
        if (pages[i].above == page)
            return 1;
    return 0;
}

/* The page that leads to those below `above`, one row each. */
static uint32_t write_links(int above, uint32_t options, uint32_t paper, uint32_t text)
{
    int below[PAGES], count = 0;
    uint32_t items;

    for (int i = 0; i < PAGES; i++)
        if (pages[i].above == above)
            below[count++] = i;
    items = write_list((uint32_t)count, ITEM_SIZE);
    for (int k = 0; k < count; k++) {
        const int i = below[k];

        ours.link[i] = write_link(text, 0.3f + 0.09f * (float)k, pages[i].caption[language()],
                                  COMMAND_OPEN, LINK_TO_PAGE, pages[i].name);
        write_item(items + k * ITEM_SIZE, ITEM_TEXT, pages[i].name);
    }
    return write_page(options, paper, items);
}

static uint32_t write_question(uint32_t like)
{
    static const char *const question[LANGUAGES] = { "Exit the game?", "Spiel beenden?", "Quitter le jeu ?" };
    static const char *const no[LANGUAGES] = { "No", "Nein", "Non" }, *const yes[LANGUAGES] = { "Yes", "Ja", "Oui" };
    const uint32_t dialog = copy_of(like, DIALOG_SIZE), answers = write_list(2, ANSWER_SIZE);

    MEM32(answers + ANSWER_TEXT) = write_text(no[language()]);
    MEM32(answers + ANSWER_COMMAND) = COMMAND_CANCEL;
    MEM32(answers + ANSWER_SIZE + ANSWER_TEXT) = write_text(yes[language()]);
    MEM32(answers + ANSWER_SIZE + ANSWER_COMMAND) = COMMAND_EXIT;
    MEM32(dialog + DIALOG_ANSWERS) = answers;
    MEM32(dialog + DIALOG_TEXT) = write_text(question[language()]);
    return dialog;
}

static void write_pages(uint32_t types)
{
    const uint32_t options = find_in(types, "UIDDMenuDef", "PauseOptions");
    const uint32_t empty = find_in(types, "UIDDMenuDef", "PauseTest");
    const uint32_t text = find_in(types, "UIDDTextIconDef", "opt.video");
    const uint32_t credits = find_in(types, "UIDDTextIconDef", CREDITS);
    const uint32_t choice = find_in(types, "UIDDAdjustableIconDef", "video.hidehud");
    const uint32_t quit = find_in(types, "UIDDDialogMenuDef", "QuitGame");
    uint32_t theirs[GAME_PAGES], paper;
    int complete = options && empty && text && credits && choice && quit;

    for (int i = 0; i < GAME_PAGES; i++)
        complete &= (theirs[i] = find_in(types, "UIDDMenuDef", game_pages[i])) != 0;
    ours.types = types;
    ours.start = 0;
    if (!complete) {
        fprintf(stderr, "[MENU] the menus are not as expected, ours stay out\n");
        return;
    }
    if (!ours.memory)
        ours.memory = xbox_HeapAlloc(MEMORY, 16);
    ours.used = 0;

    for (int i = 0; i < GAME_PAGES; i++)
        write_game_page(i, theirs[i], credits);
    ours.exit_dialog = write_question(quit);
    for (int i = 0; i < MOVED; i++)
        if ((ours.moved[i] = find_in(types, "UIDDAdjustableIconDef", moved[i].name))) {
            ours.moved[i] = copy_of(ours.moved[i], CHOICE_SIZE);
            MEMF(ours.moved[i] + CHOICE_Y) += moved[i].down;
        }

    paper = MEM32(empty + PAGE_PICTURE);
    for (int i = 0; i < PAGES; i++)
        if (has_pages_below(i))
            ours.page[i][0] = write_links(i, options, paper, text);
        else
            write_choices(i, options, paper, choice, text);
    ours.start = write_links(START, options, paper, text);
}

/* Which entry of the list is set now. */
static uint32_t position(const Choice *choice)
{
    return entry_for(choice, current(choice));
}

/* What stands on the page follows when one choice changes others. */
static void show_settings(void)
{
    for (int i = 0; i < CHOICES; i++)
        if (shown[i] && MEM32(shown[i] + SHOWN_RECORD) == ours.choice[i])
            MEM32(shown[i] + SHOWN_VALUE) = position(&choices[i]);
}

/* What the picture of 2004 leaves out, so that choosing it leaves that picture. */
static int of_the_picture(SettingId id)
{
    switch (id) {
    case SETTING_WIDESCREEN: case SETTING_RENDER_SCALE: case SETTING_ANTI_ALIASING: case SETTING_ANISOTROPY:
    case SETTING_DETAIL: case SETTING_TEXTURE_PACKS: case SETTING_SHARPEN: case SETTING_BLOOM: case SETTING_COLORS:
        return 1;
    default:
        return 0;
    }
}

static void choose(const Choice *choice, uint32_t value)
{
    if (value >= entries_of(choice) || value == position(choice))
        return;
    if (choice->setting == SETTINGS) {
        picture_stage_change(choice->values[value]);
    } else if (choice->setting == SETTING_TEXTURE_PACKS) {
        packs_choose((int)value);
    } else if (choice->setting == SETTING_KEYS) {
        key_set_change((KeySet)choice->values[value]);
    } else {
        setting_change(choice->setting, choice->values[value]);
        if (of_the_picture(choice->setting))
            setting_change(SETTING_ORIGINAL_PICTURE, 0);
    }
    show_settings();
}

static uint32_t find_page(uint32_t name)
{
    for (int i = 0; i < GAME_PAGES; i++)
        if (same(name, game_pages[i])) {
            ours.open = i;
            return ours.game_page[i];
        }
    for (int i = 0; i < PAGES; i++) {
        if (same(name, pages[i].name))
            return ours.page[i][0];
        for (int part = 1; part < PARTS; part++)
            if (ours.page[i][part] && same(name, part_names[i][part]))
                return ours.page[i][part];
    }
    return same(name, PAGE_OURS) ? ours.start : 0;
}

static uint32_t find_text(uint32_t name)
{
    for (int i = 0; i < ENTRIES; i++)
        if (same(name, entries[i].name))
            return ours.entry[ours.open][i];
    for (int i = 0; i < PAGES; i++) {
        if (same(name, pages[i].name))
            return ours.link[i];
        for (int part = 0; part + 1 < PARTS; part++)
            if (ours.next[i][part] && same(name, next_names[i][part]))
                return ours.next[i][part];
    }
    return 0;
}

/* 0 for what is not ours. */
static uint32_t find_ours(uint32_t set, uint32_t row, uint32_t name)
{
    const uint32_t type = MEM32(row + ROW_NAME);

    if (same(type, "UIDDMenuDef")) {
        if (ours.types != MEM32(set + SET_TYPES))
            write_pages(MEM32(set + SET_TYPES));
        ours.with_controller = same(name, "PauseOptionsControlsRemapXBox");
        return ours.start ? find_page(name) : 0;
    }
    if (!ours.start)
        return 0;
    if (same(type, "UIDDTextIconDef"))
        return find_text(name);
    if (same(type, "UIDDDialogMenuDef"))
        return same(name, DIALOG_EXIT) ? ours.exit_dialog : 0;
    if (same(type, "UIDDAdjustableIconDef")) {
        for (int i = 0; i < MOVED; i++)
            if (same(name, moved[i].name))
                return ours.moved[i];
        for (int i = 0; i < CHOICES; i++)
            if (same(name, choices[i].name))
                return ours.choice[i];
    }
    return 0;
}

int menu_shows_controller(void)
{
    return ours.with_controller;
}

void menu_find_record(void)
{
    const uint32_t set = g_ecx, row = MEM32(g_esp + 4), name = MEM32(g_esp + 8);
    uint32_t record = 0;

    if (row && name) {
        record = find_ours(set, row, name);
        if (!record)
            record = find(row, text_at(name));
    }
    g_eax = record;
    g_esp += 4 + 2 * 4;
}

/* Which of our choices a value belongs to, NULL for the game's. */
static const Choice *owner(uint32_t name)
{
    const char *text;

    if (!name || strncmp(text = text_at(name), VALUE_PREFIX, sizeof VALUE_PREFIX - 1))
        return NULL;
    for (int i = 0; i < CHOICES; i++) {
        const size_t length = strlen(choices[i].name);

        if (!strncmp(text + 1, choices[i].name, length) && !strcmp(text + 1 + length, VALUE_END))
            return &choices[i];
    }
    return NULL;
}

/* The arguments stay on the stack, as C functions leave them. */
static uint32_t call(uint32_t function, int count, const uint32_t *arguments)
{
    for (int i = count - 1; i >= 0; i--)
        PUSH32(g_esp, arguments[i]);
    PUSH32(g_esp, 0);
    recomp_lookup(function)();
    g_esp += 4 * (uint32_t)count;
    return g_eax;
}

void menu_read_value(const MenuAddresses *game)
{
    const uint32_t list = g_ecx, name = MEM32(g_esp + 4), otherwise = MEM32(g_esp + 8);
    const Choice *choice = owner(name);

    if (choice) {
        g_eax = position(choice);
    } else {
        /* The answer takes the place of the first argument. */
        const uint32_t result = g_esp + 4, hash = call(game->hash_name, 1, &name);
        const uint32_t arguments[] = { game->values, list, 0, hash, result, otherwise };

        call(game->read_value, 6, arguments);
        g_eax = MEM32(result);
    }
    g_esp += 4 + 2 * 4;
}

void menu_write_value(const MenuAddresses *game)
{
    const uint32_t list = g_ecx, name = MEM32(g_esp + 4), value = MEM32(g_esp + 8);
    const Choice *choice = owner(name);

    if (choice) {
        choose(choice, MEM32(value));
    } else {
        const uint32_t hash = call(game->hash_name, 1, &name);
        const uint32_t arguments[] = { game->values, list, 0, hash, value };

        call(game->write_value, 5, arguments);
    }
    g_esp += 4 + 2 * 4;
}

void menu_choice_made(void)
{
    for (int i = 0; i < CHOICES; i++)
        if (ours.choice[i] && MEM32(g_ecx + SHOWN_RECORD) == ours.choice[i])
            shown[i] = g_ecx;
}

/* The game writes its menu text in ink at 78 % opacity, so its drawings show through
 * every letter; with our picture the ink is solid, with the original the game's own. */
void menu_frame(const MenuAddresses *game)
{
    const float alpha = setting(SETTING_ORIGINAL_PICTURE) ? MEMF(game->ink_alpha) : 1.0f;

    for (uint32_t i = 0; i < INK_COLOURS; i++)
        MEMF(game->ink + COLOUR_SIZE * i + COLOUR_ALPHA) = alpha;
}

void menu_command(void)
{
    if (MEM32(g_esp + 4) == COMMAND_EXIT)
        window_close_game();
}
