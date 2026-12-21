#include "recomp.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

/* The header of an Xbox program, written as the toolkit's xbe_parser writes it: the
 * stages after it read that file. */
enum {
    BASE = 0x104, IMAGE_SIZE = 0x10C, TIME = 0x114, CERTIFICATE = 0x118, SECTION_COUNT = 0x11C,
    SECTION_HEADERS = 0x120, ENTRY_POINT = 0x128, TLS = 0x12C, DEBUG_PATH = 0x14C, KERNEL_THUNKS = 0x158,
    LIBRARY_COUNT = 0x160, LIBRARIES = 0x164,
    SECTION_HEADER = 56, LIBRARY = 16,
};
/* The entry point and the kernel's table are scrambled, differently on kits for developers. */
static const uint32_t ENTRY_RETAIL = 0xA8FC57AB, ENTRY_DEBUG = 0x94859D4B;
static const uint32_t THUNKS_RETAIL = 0x5B6D40B6, THUNKS_DEBUG = 0xEFB1F152;

static const char *path;
static const uint8_t *data;
static size_t size;
static uint32_t base, section_count, *section_starts, *section_sizes, *section_files;

static uint32_t u32(uint64_t at)
{
    if (at + 4 > size)
        fail("%s is cut short: nothing at 0x%llX.", path, (unsigned long long)at);
    return (uint32_t)data[at] | (uint32_t)data[at + 1] << 8 | (uint32_t)data[at + 2] << 16
           | (uint32_t)data[at + 3] << 24;
}

static uint16_t u16(uint64_t at)
{
    if (at + 2 > size)
        fail("%s is cut short: nothing at 0x%llX.", path, (unsigned long long)at);
    return (uint16_t)(data[at] | data[at + 1] << 8);
}

/* Escaped as Python's json does: everything outside space to tilde. */
static void put_code(FILE *out, uint32_t code)
{
    static const char plain[] = "\\\"\b\f\n\r\t", short_form[] = "\\\"bfnrt";
    const char *found = code && code < 0x80 ? strchr(plain, (int)code) : NULL;

    if (found)
        fprintf(out, "\\%c", short_form[found - plain]);
    else if (code >= 0x20 && code <= 0x7E)
        fputc((int)code, out);
    else if (code > 0xFFFF)
        fprintf(out, "\\u%04x\\u%04x", 0xD800 + ((code - 0x10000) >> 10), 0xDC00 + ((code - 0x10000) & 0x3FF));
    else
        fprintf(out, "\\u%04x", code);
}

/* ASCII; every other byte becomes U+FFFD, as Python decodes it. */
static void put_bytes(FILE *out, uint64_t at, size_t longest, bool to_zero)
{
    size_t length = 0;

    while (at + length < size && length < longest && (!to_zero || data[at + length]))
        length++;
    /* The names of the libraries are padded with zeros, which are left out. */
    while (!to_zero && length && !data[at + length - 1])
        length--;
    fputc('"', out);
    for (size_t i = 0; i < length; i++)
        put_code(out, data[at + i] < 0x80 ? data[at + i] : 0xFFFD);
    fputc('"', out);
}

static void put_utf16(FILE *out, uint64_t at, size_t units)
{
    uint32_t codes[64];
    size_t count = 0;

    for (size_t i = 0; i < units; i++) {
        const uint32_t unit = u16(at + 2 * i);

        if (unit >= 0xD800 && unit < 0xDC00 && i + 1 < units && u16(at + 2 * i + 2) >= 0xDC00
            && u16(at + 2 * i + 2) < 0xE000) {
            codes[count++] = 0x10000 + ((unit - 0xD800) << 10) + (u16(at + 2 * i + 2) - 0xDC00u);
            i++;
        } else {
            codes[count++] = unit >= 0xD800 && unit < 0xE000 ? 0xFFFD : unit;
        }
    }
    while (count && !codes[count - 1])
        count--;
    fputc('"', out);
    for (size_t i = 0; i < count; i++)
        put_code(out, codes[i]);
    fputc('"', out);
}

static bool section_of(uint32_t address, uint64_t *file_at)
{
    for (uint32_t i = 0; i < section_count; i++) {
        if (address >= section_starts[i] && address - section_starts[i] < section_sizes[i]) {
            *file_at = (uint64_t)section_files[i] + (address - section_starts[i]);
            return true;
        }
    }
    return false;
}

/* The headers lie at the base as they are in the file. */
static bool file_offset(uint32_t address, uint64_t *file_at)
{
    if (address < base)
        return false;
    if (address < base + 0x1000ull || !section_of(address, file_at))
        *file_at = address - base;
    return true;
}

static bool in_program(uint32_t address, uint32_t image_size)
{
    return address >= base && address - base < image_size;
}

static void put_flags(FILE *out, uint32_t flags)
{
    static const char *const names[] = { "W", "PRE", "X", "INS", "HRO", "TRO" };
    bool any = false;

    fputc('"', out);
    for (int i = 0; i < 6; i++) {
        if (flags & (1u << i)) {
            fprintf(out, "%s%s", any ? ", " : "", names[i]);
            any = true;
        }
    }
    fprintf(out, "%s\"", any ? "" : "NONE");
}

static void put_date(FILE *out, uint32_t seconds)
{
    const time_t moment = (time_t)seconds;
    const struct tm *date = gmtime(&moment);
    char text[64];

    if (!date || !strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S UTC", date))
        snprintf(text, sizeof text, "0x%08X", seconds);
    fprintf(out, "\"%s\"", text);
}

static void put_kernel_imports(FILE *out, uint32_t thunks)
{
    uint64_t start;
    bool any = false;

    fprintf(out, "  \"kernel_imports\": [");
    if (thunks) {
        if (!section_of(thunks, &start))
            start = thunks - base;
        for (uint64_t at = start; at + 4 <= size && u32(at); at += 4) {
            const uint32_t value = u32(at), ordinal = value & 0x7FFFFFFF;

            if (!(value & 0x80000000))
                continue;
            fprintf(out, "%s\n    {\n      \"ordinal\": %u,\n      \"name\": ", any ? "," : "", ordinal);
            if (ordinal < kernel_name_count && kernel_names[ordinal])
                fprintf(out, "\"%s\"", kernel_names[ordinal]);
            else
                fprintf(out, "\"Unknown_%u\"", ordinal);
            fprintf(out, ",\n      \"thunk_addr\": \"0x%08X\"\n    }", (uint32_t)(thunks + (at - start)));
            any = true;
        }
    }
    fprintf(out, "%s],\n", any ? "\n  " : "");
}

static void write_analysis(FILE *out)
{
    const uint32_t image_size = u32(IMAGE_SIZE), certificate = u32(CERTIFICATE) - base;
    const uint32_t entry = u32(ENTRY_POINT), libraries = u32(LIBRARIES), library_count = u32(LIBRARY_COUNT);
    const uint32_t headers = u32(SECTION_HEADERS) - base, tls = u32(TLS), debug_path = u32(DEBUG_PATH);
    /* A kit's program is recognised by where its entry point lands. */
    const bool retail = in_program(entry ^ ENTRY_RETAIL, image_size) || !in_program(entry ^ ENTRY_DEBUG, image_size);
    const uint32_t thunks = u32(KERNEL_THUNKS) ^ (retail ? THUNKS_RETAIL : THUNKS_DEBUG);
    uint64_t at;

    fprintf(out, "{\n  \"title\": ");
    put_utf16(out, (uint64_t)certificate + 12, 40);
    fprintf(out, ",\n  \"title_id\": \"0x%08X\",\n  \"type\": \"%s\",\n  \"build_date\": ", u32((uint64_t)certificate + 8),
            retail ? "retail" : "debug");
    put_date(out, u32(TIME));
    fprintf(out, ",\n  \"xdk_version\": %u,\n  \"build_path\": ",
            libraries && library_count ? u16((uint64_t)libraries - base + 12) : 0);
    if (debug_path && file_offset(debug_path, &at))
        put_bytes(out, at, 256, true);
    else
        fprintf(out, "\"\"");
    fprintf(out, ",\n  \"base_address\": \"0x%08X\",\n  \"image_size\": %u,\n  \"entry_point\": \"0x%08X\","
            "\n  \"kernel_thunk_addr\": \"0x%08X\",\n  \"sections\": [", base, image_size,
            entry ^ (retail ? ENTRY_RETAIL : ENTRY_DEBUG), thunks);
    for (uint32_t i = 0; i < section_count; i++) {
        const uint64_t header = (uint64_t)headers + (uint64_t)i * SECTION_HEADER;
        const uint32_t flags = u32(header), name = u32(header + 20);

        fprintf(out, "%s\n    {\n      \"name\": ", i ? "," : "");
        if (name && name >= base && name - base < size)
            put_bytes(out, name - base, 32, true);
        else
            fprintf(out, "\"\"");
        fprintf(out, ",\n      \"virtual_addr\": \"0x%08X\",\n      \"virtual_size\": %u,\n      \"raw_addr\": \"0x%08X\","
                "\n      \"raw_size\": %u,\n      \"flags\": ", u32(header + 4), u32(header + 8), u32(header + 12),
                u32(header + 16));
        put_flags(out, flags);
        fprintf(out, ",\n      \"writable\": %s,\n      \"executable\": %s\n    }", flags & 1 ? "true" : "false",
                flags & 4 ? "true" : "false");
    }
    fprintf(out, "%s],\n  \"libraries\": [", section_count ? "\n  " : "");
    for (uint32_t i = 0; libraries && i < library_count; i++) {
        const uint64_t library = (uint64_t)libraries - base + (uint64_t)i * LIBRARY;

        if (library + LIBRARY > size)
            fail("%s is cut short: its libraries are missing.", path);
        fprintf(out, "%s\n    {\n      \"name\": ", i ? "," : "");
        put_bytes(out, library, 8, false);
        fprintf(out, ",\n      \"version\": \"%u.%u.%u\",\n      \"flags\": \"0x%04X\"\n    }", u16(library + 8),
                u16(library + 10), u16(library + 12), u16(library + 14));
    }
    fprintf(out, "%s],\n", libraries && library_count ? "\n  " : "");
    put_kernel_imports(out, thunks);
    if (tls && file_offset(tls, &at))
        fprintf(out, "  \"tls\": {\n    \"index_addr\": \"0x%08X\",\n    \"zero_fill_size\": %u\n  }\n}", u32(at + 8),
                u32(at + 16));
    else
        fprintf(out, "  \"tls\": null\n}");
}

static void xbe_analyse(const char *xbe, const char *target)
{
    FILE *out;
    uint32_t headers;

    path = xbe;
    data = read_whole(xbe, &size);
    if (size < 0x178 || memcmp(data, "XBEH", 4))
        fail("%s is not an Xbox program.", xbe);
    base = u32(BASE);
    section_count = u32(SECTION_COUNT);
    headers = u32(SECTION_HEADERS) - base;
    if ((uint64_t)section_count * SECTION_HEADER > size)
        fail("%s names %u sections, more than it can hold.", xbe, section_count);
    section_starts = must(calloc(section_count + 1, sizeof *section_starts));
    section_sizes = must(calloc(section_count + 1, sizeof *section_sizes));
    section_files = must(calloc(section_count + 1, sizeof *section_files));
    for (uint32_t i = 0; i < section_count; i++) {
        const uint64_t header = (uint64_t)headers + (uint64_t)i * SECTION_HEADER;

        section_starts[i] = u32(header + 4);
        section_sizes[i] = u32(header + 8);
        section_files[i] = u32(header + 12);
    }
    if (!(out = fopen(target, "wb")))
        fail("Cannot write %s.", target);
    write_analysis(out);
    if (ferror(out) | fclose(out))
        fail("Cannot write %s.", target);
    free(section_starts);
    free(section_sizes);
    free(section_files);
    free((void *)data);
}

int parse_main(int argc, char **argv)
{
    if (argc != 3 || strcmp(argv[1], "--json"))
        fail("recomp parse XBE --json FILE");
    xbe_analyse(argv[0], argv[2]);
    printf("JSON exported to: %s\n", argv[2]);
    return 0;
}
