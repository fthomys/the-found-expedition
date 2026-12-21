#include "recomp.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

void (*fail_report)(const char *reason);

void fail(const char *format, ...)
{
    va_list arguments;
    char *reason;
    int length;

    fflush(stdout);
    va_start(arguments, format);
    length = vsnprintf(NULL, 0, format, arguments);
    va_end(arguments);
    reason = malloc((size_t)(length > 0 ? length : 0) + 1);
    va_start(arguments, format);
    if (reason)
        vsnprintf(reason, (size_t)length + 1, format, arguments);
    va_end(arguments);
    fprintf(stderr, "%s\n", reason ? reason : format);
    if (fail_report)
        fail_report(reason ? reason : format);
    exit(1);
}

void *must(void *memory)
{
    if (!memory)
        fail("Out of memory.");
    return memory;
}

void list_add(List *list, uint32_t value)
{
    if (list->count == list->room) {
        list->room = list->room ? 2 * list->room : 16;
        list->at = must(realloc(list->at, list->room * sizeof *list->at));
    }
    list->at[list->count++] = value;
}

static int by_value(const void *a, const void *b)
{
    const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;

    return (x > y) - (x < y);
}

void list_sort(List *list)
{
    if (list->count > 1)
        qsort(list->at, list->count, sizeof *list->at, by_value);
}

static size_t slot_of(const Map *map, uint32_t key)
{
    size_t slot = (key * 2654435761u) & (map->slot_count - 1);

    while (map->slots[slot] && map->keys.at[map->slots[slot] - 1] != key)
        slot = (slot + 1) & (map->slot_count - 1);
    return slot;
}

bool map_get(const Map *map, uint32_t key, uint32_t *value)
{
    uint32_t found;

    if (!map->slot_count || !(found = map->slots[slot_of(map, key)]))
        return false;
    if (value)
        *value = map->values.at[found - 1];
    return true;
}

void map_set(Map *map, uint32_t key, uint32_t value)
{
    size_t slot;

    if (2 * (map->keys.count + 1) > map->slot_count) {
        map->slot_count = map->slot_count ? 2 * map->slot_count : 64;
        free(map->slots);
        map->slots = must(calloc(map->slot_count, sizeof *map->slots));
        for (size_t i = 0; i < map->keys.count; i++)
            map->slots[slot_of(map, map->keys.at[i])] = (uint32_t)i + 1;
    }
    slot = slot_of(map, key);
    if (map->slots[slot]) {
        map->values.at[map->slots[slot] - 1] = value;
        return;
    }
    list_add(&map->keys, key);
    list_add(&map->values, value);
    map->slots[slot] = (uint32_t)map->keys.count;
}

void map_clear(Map *map)
{
    map->keys.count = map->values.count = 0;
    if (map->slots)
        memset(map->slots, 0, map->slot_count * sizeof *map->slots);
}

uint8_t *read_whole(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    uint8_t *data;
    long length;

    if (!file || fseek(file, 0, SEEK_END) || (length = ftell(file)) < 0 || fseek(file, 0, SEEK_SET))
        fail("Cannot read %s.", path);
    data = must(malloc((size_t)length + 1));
    if (fread(data, 1, (size_t)length, file) != (size_t)length)
        fail("Cannot read %s.", path);
    fclose(file);
    data[length] = 0;
    if (size)
        *size = (size_t)length;
    return data;
}

/* JSON -------------------------------------------------------------------- */

static const char *json_path, *at;

static void blanks(void)
{
    at += strspn(at, " \t\r\n");
}

static char *string(void)
{
    char *text = must(malloc(strcspn(at + 1, "\"") + 1)), *out;
    size_t room = strcspn(at + 1, "\"") + 1;

    out = text;
    for (at++; *at != '"'; at++) {
        unsigned code = (unsigned char)*at;

        if (!code)
            fail("%s: a text without an end", json_path);
        if (code == '\\') {
            static const char from[] = "bfnrt", to[] = "\b\f\n\r\t";
            const char *escape;

            code = (unsigned char)*++at;
            if (code == 'u') {
                /* Our files are in ASCII; what is beyond it only has to survive as something. */
                char digits[5] = { 0 };

                memcpy(digits, at + 1, strnlen(at + 1, 4));
                code = (unsigned)strtoul(digits, NULL, 16);
                code = code < 128 ? code : '?';
                at += strlen(digits);
            } else if (code && (escape = strchr(from, (int)code))) {
                code = (unsigned char)to[escape - from];
            }
        }
        if ((size_t)(out - text) + 1 >= room) {
            const size_t used = (size_t)(out - text);

            text = must(realloc(text, room = 2 * room + 16));
            out = text + used;
        }
        *out++ = (char)code;
    }
    *out = 0;
    at++;
    return text;
}

static Json *value(void)
{
    Json *json = must(calloc(1, sizeof *json));

    blanks();
    if (*at == '{' || *at == '[') {
        const char end = *at == '{' ? '}' : ']';
        Json **next = &json->first;

        json->kind = *at++ == '{' ? JSON_OBJECT : JSON_LIST;
        for (blanks(); *at != end; blanks()) {
            char *name = NULL;

            if (json->kind == JSON_OBJECT) {
                if (*at != '"')
                    fail("%s: a name is missing", json_path);
                name = string();
                blanks();
                if (*at++ != ':')
                    fail("%s: no value for %s", json_path, name);
            }
            *next = value();
            (*next)->name = name;
            next = &(*next)->next;
            blanks();
            if (*at == ',')
                at++;
            else if (*at != end)
                fail("%s: a comma is missing", json_path);
        }
        at++;
    } else if (*at == '"') {
        json->kind = JSON_STRING;
        json->text = string();
    } else if (!strncmp(at, "true", 4) || !strncmp(at, "null", 4)) {
        json->kind = *at == 't' ? JSON_TRUE : JSON_NULL;
        at += 4;
    } else if (!strncmp(at, "false", 5)) {
        json->kind = JSON_FALSE;
        at += 5;
    } else {
        char *end;

        json->kind = JSON_NUMBER;
        json->number = strtod(at, &end);
        if (end == at)
            fail("%s: not JSON", json_path);
        at = end;
    }
    return json;
}

Json *json_read(const char *path)
{
    char *text = (char *)read_whole(path, NULL);
    Json *json;

    json_path = path;
    at = text;
    json = value();
    free(text);
    return json;
}

void json_free(Json *json)
{
    while (json) {
        Json *next = json->next;

        json_free(json->first);
        free(json->text);
        free(json->name);
        free(json);
        json = next;
    }
}

const Json *json_find(const Json *object, const char *name)
{
    const Json *item = object && object->kind == JSON_OBJECT ? object->first : NULL;

    while (item && strcmp(item->name, name))
        item = item->next;
    return item;
}

const char *json_text(const Json *object, const char *name)
{
    const Json *item = json_find(object, name);

    return item && item->kind == JSON_STRING ? item->text : NULL;
}

uint32_t json_number(const Json *object, const char *name)
{
    const Json *item = json_find(object, name);

    if (item && item->kind == JSON_NUMBER)
        return (uint32_t)item->number;
    if (!item || item->kind != JSON_STRING)
        fail("%s: no number %s", json_path, name);
    return (uint32_t)strtoul(item->text, NULL, 0);
}
