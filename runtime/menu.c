#include "menu.h"

#include <stdio.h>
#include <string.h>

#include "recomp_types.h"
#include "settings.h"
#include "xbox_memory_layout.h"

/* Records of the game's data set `ui`, see docs/game-notes.md. */
enum {
    SET_TYPES = 0x14,           /* a data set's pointer to its types: */
    TYPES_COUNT = 0x04, TYPES_ROWS = 0x08,
    ROW_NAME = 0x00, ROW_RECORDS = 0x04, ROW_NAMES = 0x08, ROW_COUNT = 0x0C, ROW_BYTES = 0x10,
    ROW_SIZE = 0x14,

    PAGE_PICTURE = 0x38, PAGE_ITEMS = 0x3C, PAGE_SIZE = 0x48,
    ITEM_TEXT = 2, ITEM_CHOICE = 4, ITEM_SIZE = 0x0C,

    TEXT_X = 0x00, TEXT_Y = 0x08, TEXT_LINK_KIND = 0x14, TEXT_LINK = 0x18, TEXT_CAPTION = 0x20,
    TEXT_HEIGHT = 0x2C, TEXT_SIZE = 0x4C,
    CHOICE_VALUE_X = 0x00, CHOICE_LIST = 0x18, CHOICE_DEFAULT = 0x1C, CHOICE_X = 0x24, CHOICE_Y = 0x2C,
    CHOICE_CAPTION = 0x44, CHOICE_HEIGHT = 0x48, CHOICE_SIZE = 0x68,

    /* A choice on a page that is shown. */
    SHOWN_RECORD = 0x110, SHOWN_VALUE = 0x118,

    LINK_TO_PAGE = 1,
    MEMORY = 0x4000
};

#define PAGE_OPTIONS "PauseOptions"
#define PAGE_OURS "FoundExpedition"
#define PREFIX "fe."
/* A choice's value is called 4, its kind, then its name and this. */
#define VALUE_PREFIX "4" PREFIX
#define VALUE_END "AdjustableValue"

enum { ENGLISH, GERMAN, LANGUAGES };
enum { STAGE_ORIGINAL, STAGE_GOOD, STAGE_BEST, STAGE_OWN };
enum { MOST_VALUES = 9 };

typedef struct {
    const char *name;
    SettingId setting;          /* SETTINGS for the stage of the picture */
    const char *caption[LANGUAGES];     /* Latin-1 */
    int count;
    int values[MOST_VALUES];
    const char *labels[LANGUAGES][MOST_VALUES];
} Choice;

static const Choice choices[] = {
    { PREFIX "picture", SETTINGS, { "Picture", "Bild" }, 4,
      { STAGE_ORIGINAL, STAGE_GOOD, STAGE_BEST, STAGE_OWN },
      { { "As in 2004", "Good", "Best", "Custom" },
        { "Wie 2004", "Sch\xF6n", "Maximal", "Eigenes" } } },
    { PREFIX "render-scale", SETTING_RENDER_SCALE, { "Resolution", "Aufl\xF6sung" }, 8,
      { 0, 1, 2, 3, 4, 5, 6, 8 },
      { { "Screen", "480", "960", "1440", "1920", "2400", "2880", "3840" },
        { "Bildschirm", "480", "960", "1440", "1920", "2400", "2880", "3840" } } },
    { PREFIX "anti-aliasing", SETTING_ANTI_ALIASING, { "Smooth Edges", "Glatte Kanten" }, 4,
      { 1, 2, 4, 8 },
      { { "Off", "2x", "4x", "8x" }, { "Aus", "2x", "4x", "8x" } } },
    { PREFIX "anisotropy", SETTING_ANISOTROPY, { "Sharp Textures", "Scharfe Texturen" }, 5,
      { 1, 2, 4, 8, 16 },
      { { "Off", "2x", "4x", "8x", "16x" }, { "Aus", "2x", "4x", "8x", "16x" } } },
    { PREFIX "widescreen", SETTING_WIDESCREEN, { "Widescreen", "Breitbild" }, 2, { 0, 1 },
      { { "Off", "On" }, { "Aus", "An" } } },
    { PREFIX "fullscreen", SETTING_FULLSCREEN, { "Full Screen", "Vollbild" }, 2, { 0, 1 },
      { { "Off", "On" }, { "Aus", "An" } } },
};
enum { CHOICES = sizeof choices / sizeof choices[0] };

/* These move up a little on the game's page, so that ours fits under them and
 * above the drawings. */
static const struct { const char *name; float y; } moved[] = {
    { "opt.controls", 0.395f }, { "opt.audio", 0.468f }, { "opt.video", 0.541f }
};
enum { MOVED = sizeof moved / sizeof moved[0] };
#define LINK_Y 0.614f

/* Where our records are in the game's memory. */
static struct {
    uint32_t memory, used;
    uint32_t types;             /* what they were made from */
    uint32_t options, page;
    uint32_t link, moved[MOVED];        /* text items */
    uint32_t choice[CHOICES];
} ours;
static uint32_t shown[CHOICES]; /* objects on the page */

static uint32_t entry_of(const Choice *choice, int value)
{
    for (int i = 0; i < choice->count; i++)
        if (choice->values[i] >= value)
            return (uint32_t)i;
    return (uint32_t)choice->count - 1;
}

static int language(void)
{
    return strcmp(FE_VERSION, "germany") ? ENGLISH : GERMAN;
}

static const char *text_at(uint32_t address)
{
    return (const char *)XBOX_PTR(address);
}

static int same(uint32_t address, const char *text)
{
    return address && !strcmp(text_at(address), text);
}

/* Looking up ------------------------------------------------------------- */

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

/* Writing records -------------------------------------------------------- */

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

static void write_item(uint32_t at, uint32_t kind, uint32_t name)
{
    MEM32(at) = kind;
    MEM32(at + 4) = name;
    MEM32(at + 8) = 0;
}

static void write_choice(int i, float y, uint32_t like)
{
    const Choice *choice = &choices[i];
    const uint32_t record = copy_of(like, CHOICE_SIZE);
    const uint32_t list = write_list((uint32_t)choice->count, 4);

    for (int j = 0; j < choice->count; j++)
        MEM32(list + 4 * j) = write_text(choice->labels[language()][j]);
    MEMF(record + CHOICE_X) = 0.21f;
    MEMF(record + CHOICE_Y) = y;
    MEMF(record + CHOICE_VALUE_X) = 0.49f;
    /* The game's own "Default Values" takes it from here. */
    MEM32(record + CHOICE_DEFAULT) = entry_of(choice, choice->setting == SETTINGS ? STAGE_GOOD
                                              : setting_default(choice->setting));
    MEM32(record + CHOICE_LIST) = list;
    MEM32(record + CHOICE_CAPTION) = write_text(choice->caption[language()]);
    ours.choice[i] = record;
}

static uint32_t write_link(uint32_t like)
{
    const uint32_t record = copy_of(like, TEXT_SIZE);

    MEMF(record + TEXT_Y) = LINK_Y;
    MEMF(record + TEXT_HEIGHT) = 13.0f;
    MEM32(record + TEXT_LINK_KIND) = LINK_TO_PAGE;
    MEM32(record + TEXT_LINK) = write_name(PAGE_OURS);
    MEM32(record + TEXT_CAPTION) = write_text("THE FOUND EXPEDITION");
    return record;
}

/* The game's own options with one more item, and our page. */
static void write_pages(uint32_t types)
{
    const uint32_t options = find_in(types, "UIDDMenuDef", PAGE_OPTIONS);
    const uint32_t empty = find_in(types, "UIDDMenuDef", "PauseTest");
    const uint32_t text = find_in(types, "UIDDTextIconDef", "opt.video");
    const uint32_t choice = find_in(types, "UIDDAdjustableIconDef", "video.hidehud");
    uint32_t items, theirs, count, before = 0;

    ours.types = types;
    ours.options = ours.page = 0;
    if (!options || !empty || !text || !choice) {
        fprintf(stderr, "[MENU] the options are not as expected, ours stay out\n");
        return;
    }
    if (!ours.memory)
        ours.memory = xbox_HeapAlloc(MEMORY, 16);
    ours.used = 0;

    ours.link = write_link(text);

    ours.options = copy_of(options, PAGE_SIZE);
    theirs = MEM32(options + PAGE_ITEMS);
    count = MEM32(theirs - 4);
    items = write_list(count + 1, ITEM_SIZE);
    while (before < count && !same(MEM32(theirs + before * ITEM_SIZE + 4), "options.cancel"))
        before++;
    memcpy((void *)XBOX_PTR(items), (const void *)XBOX_PTR(theirs), before * ITEM_SIZE);
    write_item(items + before * ITEM_SIZE, ITEM_TEXT, write_name(PREFIX "open"));
    memcpy((void *)XBOX_PTR(items + (before + 1) * ITEM_SIZE),
           (const void *)XBOX_PTR(theirs + before * ITEM_SIZE), (count - before) * ITEM_SIZE);
    MEM32(ours.options + PAGE_ITEMS) = items;
    for (int i = 0; i < MOVED; i++) {
        const uint32_t record = find_in(types, "UIDDTextIconDef", moved[i].name);

        ours.moved[i] = record ? copy_of(record, TEXT_SIZE) : 0;
        if (record)
            MEMF(ours.moved[i] + TEXT_Y) = moved[i].y;
    }

    ours.page = copy_of(options, PAGE_SIZE);
    MEM32(ours.page + PAGE_PICTURE) = MEM32(empty + PAGE_PICTURE);
    items = write_list(CHOICES + 1, ITEM_SIZE);
    for (int i = 0; i < CHOICES; i++) {
        write_choice(i, 0.24f + 0.085f * (float)i, choice);
        write_item(items + i * ITEM_SIZE, ITEM_CHOICE, write_name(choices[i].name));
    }
    write_item(items + CHOICES * ITEM_SIZE, ITEM_TEXT, write_name("options.default"));
    MEM32(ours.page + PAGE_ITEMS) = items;
}

/* Values ----------------------------------------------------------------- */

static const struct { int scale, anti_aliasing, anisotropy; } stages[] = {
    [STAGE_GOOD] = { 0, 4, 16 }, [STAGE_BEST] = { 0, 8, 16 }
};

static int stage(void)
{
    if (setting(SETTING_ORIGINAL_PICTURE))
        return STAGE_ORIGINAL;
    for (int i = STAGE_GOOD; i <= STAGE_BEST; i++)
        if (setting(SETTING_RENDER_SCALE) == stages[i].scale
            && setting(SETTING_ANTI_ALIASING) == stages[i].anti_aliasing
            && setting(SETTING_ANISOTROPY) == stages[i].anisotropy)
            return i;
    return STAGE_OWN;
}

static void change_stage(int wanted)
{
    setting_change(SETTING_ORIGINAL_PICTURE, wanted == STAGE_ORIGINAL);
    if (wanted != STAGE_GOOD && wanted != STAGE_BEST)
        return;
    setting_change(SETTING_RENDER_SCALE, stages[wanted].scale);
    setting_change(SETTING_ANTI_ALIASING, stages[wanted].anti_aliasing);
    setting_change(SETTING_ANISOTROPY, stages[wanted].anisotropy);
}

/* Which entry of the list is set now. */
static uint32_t position(const Choice *choice)
{
    return entry_of(choice, choice->setting == SETTINGS ? stage() : setting(choice->setting));
}

/* What stands on the page follows when one choice changes others. */
static void show_settings(void)
{
    for (int i = 0; i < CHOICES; i++)
        if (shown[i] && MEM32(shown[i] + SHOWN_RECORD) == ours.choice[i])
            MEM32(shown[i] + SHOWN_VALUE) = position(&choices[i]);
}

static void choose(const Choice *choice, uint32_t value)
{
    if (value >= (uint32_t)choice->count || value == position(choice))
        return;
    if (choice->setting == SETTINGS) {
        change_stage(choice->values[value]);
    } else {
        setting_change(choice->setting, choice->values[value]);
        if (choice->setting != SETTING_FULLSCREEN)
            setting_change(SETTING_ORIGINAL_PICTURE, 0);
    }
    show_settings();
}

/* What the game calls ---------------------------------------------------- */

static uint32_t find_ours(uint32_t set, uint32_t row, uint32_t name)
{
    const uint32_t type = MEM32(row + ROW_NAME);

    if (same(type, "UIDDMenuDef")) {
        if (ours.types != MEM32(set + SET_TYPES))
            write_pages(MEM32(set + SET_TYPES));
        if (same(name, PAGE_OPTIONS))
            return ours.options;
        if (same(name, PAGE_OURS))
            return ours.page;
    } else if (ours.page && same(type, "UIDDTextIconDef")) {
        for (int i = 0; i < MOVED; i++)
            if (same(name, moved[i].name))
                return ours.moved[i];
    }
    if (ours.page && !strncmp(text_at(name), PREFIX, sizeof PREFIX - 1)) {
        if (same(name, PREFIX "open"))
            return ours.link;
        for (int i = 0; i < CHOICES; i++)
            if (same(name, choices[i].name))
                return ours.choice[i];
    }
    return 0;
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
