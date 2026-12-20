#include "recomp.h"

#include <stdlib.h>
#include <string.h>

enum { LONGEST_INSTRUCTION = 15 };

struct Image image;
static uint8_t *section_of;     /* for each address of the image, its section's number + 1 */

/* The game's linker marks nearly every section as executable, so these go by name. */
static bool holds_only_data(const char *name)
{
    static const char *const names[] = { ".data", ".data1", ".rdata", ".idata", ".edata", ".reloc", ".tls" };

    for (size_t i = 0; i < sizeof names / sizeof *names; i++)
        if (!strcmp(names[i], name))
            return true;
    return false;
}

static void add_section(const Json *json)
{
    Section *section = &image.sections[image.section_count];
    const char *name = json_text(json, "name");
    uint8_t *data;

    if (!name || image.section_count == sizeof image.sections / sizeof *image.sections)
        fail("%s: too many sections, or one without a name", image.path);
    snprintf(section->name, sizeof section->name, "%s", name);
    section->address = json_number(json, "virtual_addr");
    section->size = json_number(json, "virtual_size");
    section->file_at = json_number(json, "raw_addr");
    section->file_size = json_number(json, "raw_size");
    section->executable = json_find(json, "executable") && json_find(json, "executable")->kind == JSON_TRUE;
    section->code = section->executable && section->file_size && !holds_only_data(name);
    if (section->file_at > image.file_size || section->file_size > image.file_size - section->file_at
        || section->address < image.base || section->address - image.base > image.size
        || section->size > image.size - (section->address - image.base))
        fail("%s: section %s does not fit", image.path, name);

    section->length = section->file_size;
    /* The loader fills up with zeros, and the last instruction may end in them. */
    if (section->executable && section->file_size && section->size > section->file_size) {
        const uint32_t zeros = section->size - section->file_size;

        section->length += zeros < LONGEST_INSTRUCTION - 1 ? zeros : LONGEST_INSTRUCTION - 1;
    }
    data = must(calloc(1, (size_t)section->length + LONGEST_INSTRUCTION));
    memcpy(data, image.file + section->file_at, section->file_size);
    section->data = data;
    image.section_count++;
    for (uint32_t i = 0; i < section->size; i++)
        if (!section_of[section->address - image.base + i])
            section_of[section->address - image.base + i] = (uint8_t)image.section_count;
}

void image_load(const char *path, const char *analysis)
{
    const Json *json = json_read(analysis);

    image.path = path;
    image.file = read_whole(path, &image.file_size);
    if (image.file_size < 4 || memcmp(image.file, "XBEH", 4))
        fail("%s is not an Xbox program.", path);
    image.base = json_number(json, "base_address");
    image.size = json_number(json, "image_size");
    image.entry = json_number(json, "entry_point");
    section_of = must(calloc(image.size, 1));
    for (const Json *item = json_find(json, "sections")->first; item; item = item->next)
        add_section(item);
    for (const Json *item = json_find(json, "kernel_imports")->first; item; item = item->next) {
        image.imports = must(realloc(image.imports, (size_t)(image.import_count + 1) * sizeof *image.imports));
        image.imports[image.import_count].address = json_number(item, "thunk_addr");
        image.imports[image.import_count++].name = json_find(item, "name")->text;
    }
}

const Section *section_at(uint32_t address)
{
    const int number = in_image(address) ? section_of[address - image.base] : 0;

    return number ? &image.sections[number - 1] : NULL;
}

const uint8_t *bytes_at(uint32_t address, uint32_t size)
{
    size_t offset;

    if (address < image.base + 0x1000) {
        if (address < image.base)
            return NULL;
        offset = address - image.base;
    } else {
        const Section *section = section_at(address);

        if (!section || address - section->address >= section->file_size)
            return NULL;
        offset = section->file_at + (address - section->address);
    }
    return offset + size <= image.file_size ? image.file + offset : NULL;
}

bool word_at(uint32_t address, uint32_t *value)
{
    const uint8_t *bytes = bytes_at(address, 4);

    if (bytes)
        *value = (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
    return bytes != NULL;
}

const Import *import_at(uint32_t address)
{
    for (int i = 0; i < image.import_count; i++)
        if (image.imports[i].address == address)
            return &image.imports[i];
    return NULL;
}
