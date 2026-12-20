/* Takes the game's code apart: instructions, functions and who refers to what. Writes the
 * files of the Python toolkit's tools.disasm. */

#include "recomp.h"

#include <stdlib.h>
#include <string.h>

/* What an instruction refers to. */
typedef enum { REF_CALL, REF_JUMP, REF_BRANCH, REF_READ, REF_IMMEDIATE, REF_KERNEL, REF_KINDS } RefKind;
static const char *const ref_names[REF_KINDS] = {
    "call", "jump", "cond_jump", "data_read", "data_imm", "kernel_call"
};
typedef struct {
    uint32_t from, to;
    RefKind kind;
    const Import *import;
} Ref;

/* All references to an address, in the order of the listing. */
static Ref *refs;
static uint32_t ref_count, *next_ref, *first_ref, *last_ref;
static int kinds[REF_KINDS], kind_order[REF_KINDS], kind_count;

static const char *out_folder;

static int refs_of(const Insn *insn, Ref *out)
{
    int count = 0;

    if (insn->flags & (CALL | JUMP | BRANCH)) {
        if (insn->flags & HAS_TARGET) {
            out[count++] = (Ref){ insn->address, insn->target,
                                  insn->flags & CALL ? REF_CALL : insn->flags & JUMP ? REF_JUMP : REF_BRANCH, NULL };
        } else if (insn->flags & HAS_MEMORY) {
            const Import *import = import_at(insn->memory);

            if (import)
                out[count++] = (Ref){ insn->address, insn->memory, REF_KERNEL, import };
            else if (insn->flags & CALL)
                out[count++] = (Ref){ insn->address, insn->memory, REF_CALL, NULL };
        }
        return count;
    }
    if (insn->flags & HAS_MEMORY)
        out[count++] = (Ref){ insn->address, insn->memory, REF_READ, NULL };
    if (insn->flags & HAS_IMMEDIATE)
        out[count++] = (Ref){ insn->address, insn->immediate, REF_IMMEDIATE, NULL };
    return count;
}

static void collect_refs(void)
{
    refs = must(malloc((2 * instruction_count + 1) * sizeof *refs));
    next_ref = must(calloc(2 * instruction_count + 1, sizeof *next_ref));
    first_ref = must(calloc(image.size, sizeof *first_ref));
    last_ref = must(calloc(image.size, sizeof *last_ref));
    for (size_t i = 0; i < listing.count; i++) {
        const int count = listing.at[i] == REMOVED ? 0 : refs_of(instruction(listing.at[i]), &refs[ref_count]);

        for (int j = 0; j < count; j++, ref_count++) {
            const Ref *ref = &refs[ref_count];

            if (!kinds[ref->kind]++)
                kind_order[kind_count++] = ref->kind;
            if (!in_image(ref->to))
                continue;
            /* Numbers start at 1, so that 0 ends a chain. */
            if (last_ref[ref->to - image.base])
                next_ref[last_ref[ref->to - image.base] - 1] = ref_count + 1;
            else
                first_ref[ref->to - image.base] = ref_count + 1;
            last_ref[ref->to - image.base] = ref_count + 1;
        }
    }
}

static const Ref *refs_to(uint32_t address)
{
    return in_image(address) && first_ref[address - image.base] ? &refs[first_ref[address - image.base] - 1] : NULL;
}

static const Ref *ref_after(const Ref *ref)
{
    const uint32_t next = next_ref[ref - refs];

    return next ? &refs[next - 1] : NULL;
}

/* Writing ----------------------------------------------------------------- */

static FILE *create(const char *name)
{
    char path[2048];
    FILE *file;

    snprintf(path, sizeof path, "%s/%s", out_folder, name);
    if (!(file = fopen(path, "wb")))
        fail("Cannot write %s.", path);
    setvbuf(file, NULL, _IOFBF, 1 << 20);
    return file;
}

static void finish(FILE *file, const char *name)
{
    if (ferror(file) | fclose(file))
        fail("Cannot write %s/%s.", out_folder, name);
}

static void put_text(FILE *file, const char *text, size_t length)
{
    fputc('"', file);
    for (size_t i = 0; i < length; i++) {
        const unsigned char letter = (unsigned char)text[i];
        const char *const short_one = letter ? strchr("\n\r\t\"\\", letter) : NULL;

        if (short_one)
            fprintf(file, "\\%c", "nrt\"\\"[short_one - strchr("\n\r\t\"\\", '\n')]);
        else if (letter < 0x20 || letter > 0x7E)
            fprintf(file, "\\u%04x", letter);
        else
            fputc(letter, file);
    }
    fputc('"', file);
}

static void put_addresses(FILE *file, const char *name, const List *list, const char *end)
{
    fprintf(file, "    \"%s\": [", name);
    for (size_t i = 0; i < list->count; i++)
        fprintf(file, "%s\n      \"0x%08X\"", i ? "," : "", list->at[i]);
    fprintf(file, "%s]%s", list->count ? "\n    " : "", end);
}

static int by_start(const void *a, const void *b)
{
    const uint32_t x = (*(const Function *const *)a)->start, y = (*(const Function *const *)b)->start;

    return (x > y) - (x < y);
}

static const Function **sorted_functions(void)
{
    const Function **sorted = must(malloc((function_count + 1) * sizeof *sorted));

    for (size_t i = 0; i < function_count; i++)
        sorted[i] = &functions[i];
    qsort((void *)sorted, function_count, sizeof *sorted, by_start);
    return sorted;
}

static void write_functions(const Function *const *sorted)
{
    FILE *file = create("functions.json");

    fputs("[", file);
    for (size_t i = 0; i < function_count; i++) {
        const Function *function = sorted[i];

        fprintf(file, "%s\n  {\n    \"start\": \"0x%08X\",\n    \"end\": \"0x%08X\",\n    \"size\": %u,\n"
                "    \"name\": \"%s\",\n    \"section\": \"%s\",\n    \"confidence\": %s,\n"
                "    \"detection_method\": \"%s\",\n    \"num_instructions\": %d,\n    \"has_prologue\": %s,\n",
                i ? "," : "", function->start, function->end, function->end - function->start, function->name,
                function->section ? function->section->name : "", method_confidence(function->method),
                method_name(function->method), function->instructions, function->prologue ? "true" : "false");
        put_addresses(file, "calls_to", &function->calls, ",\n");
        put_addresses(file, "called_by", &function->callers, "\n  }");
    }
    fputs(function_count ? "\n]" : "]", file);
    finish(file, "functions.json");
}

static void write_refs(void)
{
    FILE *file = create("xrefs.json");
    bool any = false;

    fputs("[", file);
    for (uint32_t address = image.base; in_image(address); address++) {
        const Insn *insn = instruction(address);
        Ref found[2];
        const int count = insn ? refs_of(insn, found) : 0;

        for (int i = 0; i < count; i++) {
            fprintf(file, "%s\n  {\n    \"from\": \"0x%08X\",\n    \"to\": \"0x%08X\",\n    \"type\": \"%s\"",
                    any ? "," : "", found[i].from, found[i].to, ref_names[found[i].kind]);
            if (found[i].import)
                fprintf(file, ",\n    \"kernel_name\": \"%s\"", found[i].import->name);
            fputs("\n  }", file);
            any = true;
        }
    }
    fputs(any ? "\n]" : "]", file);
    finish(file, "xrefs.json");
}

static void write_texts(void)
{
    FILE *file = create("strings.json");

    fputs("[", file);
    for (size_t i = 0; i < text_count; i++) {
        const Section *section = section_at(texts[i].address);

        fprintf(file, "%s\n  {\n    \"address\": \"0x%08X\",\n    \"string\": ", i ? "," : "", texts[i].address);
        put_text(file, (const char *)section->data + (texts[i].address - section->address), texts[i].length);
        fprintf(file, ",\n    \"length\": %u", texts[i].length);
        if (refs_to(texts[i].address)) {
            fputs(",\n    \"referenced_from\": [", file);
            for (const Ref *ref = refs_to(texts[i].address), *first = ref; ref; ref = ref_after(ref))
                fprintf(file, "%s\n      \"0x%08X\"", ref == first ? "" : ",", ref->from);
            fputs("\n    ]", file);
        }
        fputs("\n  }", file);
    }
    fputs(text_count ? "\n]" : "]", file);
    finish(file, "strings.json");
}

static void write_labels(void)
{
    FILE *file = create("labels.json");
    List sorted = { 0 };

    for (size_t i = 0; i < label_count; i++)
        list_add(&sorted, labels[i].address);
    list_sort(&sorted);
    fputs("[", file);
    for (size_t i = 0; i < sorted.count; i++) {
        const Label *label = label_at(sorted.at[i]);

        fprintf(file, "%s\n  {\n    \"address\": \"0x%08X\",\n    \"name\": ", i ? "," : "", label->address);
        put_text(file, label->name, strlen(label->name));
        fprintf(file, ",\n    \"type\": \"%s\",\n    \"section\": \"%s\",\n    \"confidence\": %s\n  }", label->kind,
                label->section, label->confidence);
    }
    fputs(sorted.count ? "\n]" : "]", file);
    finish(file, "labels.json");
    free(sorted.at);
}

static size_t functions_in(const Section *section)
{
    size_t count = 0;

    for (size_t i = 0; i < function_count; i++)
        count += functions[i].section == section;
    return count;
}

static void write_summary(void)
{
    FILE *file = create("summary.json");
    size_t prologues = 0;
    bool any = false;

    for (size_t i = 0; i < function_count; i++)
        prologues += functions[i].prologue;
    fputs("{\n  \"binary\": ", file);
    put_text(file, image.path, strlen(image.path));
    fprintf(file, ",\n  \"base_address\": \"0x%08X\",\n  \"entry_point\": \"0x%08X\",\n"
            "  \"total_instructions\": %zu,\n  \"total_functions\": %zu,\n  \"functions_with_prologue\": %zu,\n"
            "  \"functions_by_method\": {", image.base, image.entry, instruction_count, function_count, prologues);
    /* Each in the order it first appears. */
    for (size_t i = 0; i < function_count; i++) {
        size_t count = 0, before = 0;

        while (before < i && functions[before].method != functions[i].method)
            before++;
        if (before < i)
            continue;
        for (size_t j = i; j < function_count; j++)
            count += functions[j].method == functions[i].method;
        fprintf(file, "%s\n    \"%s\": %zu", any ? "," : "", method_name(functions[i].method), count);
        any = true;
    }
    fputs("\n  },\n  \"functions_by_section\": {", file);
    any = false;
    for (int i = 0; i < image.section_count; i++)
        if (functions_in(&image.sections[i])) {
            fprintf(file, "%s\n    \"%s\": %zu", any ? "," : "", image.sections[i].name,
                    functions_in(&image.sections[i]));
            any = true;
        }
    fprintf(file, "\n  },\n  \"total_xrefs\": %u,\n  \"xrefs_by_type\": {", ref_count);
    for (int i = 0; i < kind_count; i++)
        fprintf(file, "%s\n    \"%s\": %d", i ? "," : "", ref_names[kind_order[i]], kinds[kind_order[i]]);
    fprintf(file, "\n  },\n  \"total_labels\": %zu,\n  \"total_strings\": %zu,\n  \"kernel_imports\": %d,\n"
            "  \"sections_analyzed\": [", label_count, text_count, image.import_count);
    any = false;
    for (int i = 0; i < image.section_count; i++) {
        const Section *section = &image.sections[i];

        if (!section->code)
            continue;
        fprintf(file, "%s\n    {\n      \"name\": \"%s\",\n      \"va\": \"0x%08X\",\n      \"size\": %u,\n"
                "      \"functions\": %zu\n    }", any ? "," : "", section->name, section->address, section->size,
                functions_in(section));
        any = true;
    }
    fputs("\n  ]\n}", file);
    finish(file, "summary.json");
}

/* The listing to read ----------------------------------------------------- */

static void put_names(FILE *file, const char *caption, const List *list)
{
    if (!list->count)
        return;
    fprintf(file, "; %s: ", caption);
    for (size_t i = 0; i < list->count && i < 10; i++) {
        const Label *label = label_at(list->at[i]);

        fputs(i ? ", " : "", file);
        if (label)
            fputs(label->name, file);
        else
            fprintf(file, "0x%08X", list->at[i]);
    }
    if (list->count > 10)
        fprintf(file, " ... (+%zu more)", list->count - 10);
    fputc('\n', file);
}

static void put_instruction(FILE *file, const Section *section, const Insn *insn)
{
    const uint8_t *bytes = section->data + (insn->address - section->address);
    const Label *label = insn->flags & HAS_TARGET ? label_at(insn->target) : NULL;
    const Import *import = insn->flags & CALL && insn->flags & HAS_MEMORY ? import_at(insn->memory) : NULL;
    char hex[32];

    for (int i = 0; i < insn->size && i < 10; i++)
        snprintf(hex + 2 * i, sizeof hex - 2 * (size_t)i, "%02x", bytes[i]);
    if (insn->size > 10)
        strcpy(hex + 20, "..");
    fprintf(file, "  0x%08X  %-22s  %-8s %-30s %s%s%s\n", insn->address, hex, insn_name(insn), insn_operands(insn),
            label || import ? "; -> " : "", import ? "xbox_" : "", label ? label->name : import ? import->name : "");
}

static void write_listing(const Section *section, const Function *const *sorted)
{
    static const char line[] = "============================================================";
    char name[64];
    size_t used = 0, number = 0;
    FILE *file;

    strcpy(name, "asm/");
    for (const char *from = section->name; *from; from++)
        if (*from != '$' && *from != '.')
            name[4 + used++] = *from;
    strcpy(name + 4 + used, ".asm");
    file = create(name);
    for (size_t i = 0; i < function_count; i++)
        if (functions[i].section == section)
            mark(functions[i].end, TAKEN);
    fprintf(file, "; %s\n; Section: %s\n; VA: 0x%08X - 0x%08X\n; Size: %u bytes (%.1f KB)\n; Functions: %zu\n"
            "; Instructions: %d\n; %s\n\n", line, section->name, section->address, section->address + section->size,
            section->size, section->size / 1024.0, functions_in(section),
            instructions_between(section->address, section->address + section->size), line);
    while (number < function_count && sorted[number]->section != section)
        number++;
    for (uint32_t address = section->address; address < section->address + section->size; address++) {
        const Insn *insn = instruction(address);

        while (number < function_count && sorted[number]->start < address)
            number++;
        if (!insn)
            continue;
        if (number < function_count && sorted[number]->start == address) {
            const Function *function = sorted[number];

            fprintf(file, "\n; %s\n; Function: %s\n; Start: 0x%08X  End: 0x%08X  Size: %u bytes\n"
                    "; Detection: %s (confidence: %.2f)\n", line, function->name, function->start, function->end,
                    function->end - function->start, method_name(function->method),
                    atof(method_confidence(function->method)));
            put_names(file, "Calls", &function->calls);
            put_names(file, "Called by", &function->callers);
            fprintf(file, "; %s\n%s:\n", line, function->name);
        } else {
            if (label_at(address))
                fprintf(file, "\n%s:\n", label_at(address)->name);
            if (refs_to(address)) {
                int count = 0;

                fprintf(file, "%40s; XREF: ", "");
                for (const Ref *ref = refs_to(address); ref; ref = ref_after(ref))
                    if (count++ < 5)
                        fprintf(file, "%s0x%08X (%s)", count > 1 ? ", " : "", ref->from, ref_names[ref->kind]);
                if (count > 5)
                    fprintf(file, ", ... (+%d more)", count - 5);
                fputc('\n', file);
            }
        }
        put_instruction(file, section, insn);
        if (marked(address + insn->size, TAKEN))
            fputs("; end of function\n", file);
    }
    unmark_all(TAKEN);
    finish(file, name);
}

/* ------------------------------------------------------------------------- */

static int by_address(const void *a, const void *b)
{
    const uint32_t x = ((const Seed *)a)->address, y = ((const Seed *)b)->address;

    return (x > y) - (x < y);
}

static void read_seeds(const char *path, Seed **seeds, size_t *count)
{
    const Json *json = json_read(path);

    for (const Json *item = json->first; item; item = item->next) {
        const Json *never = json_find(item, "not_function"), *observed = json_find(item, "observed");
        const char *note = json_text(item, "note");
        const uint32_t address = json_number(item, "start");

        if (never && never->kind == JSON_TRUE) {
            mark(address, NEVER);
            continue;
        }
        *seeds = must(realloc(*seeds, (*count + 1) * sizeof **seeds));
        (*seeds)[(*count)++] = (Seed){ address, (observed && observed->kind == JSON_TRUE)
                                                    || (note && strstr(note, "observed at runtime")) };
    }
}

int disasm_main(int argc, char **argv)
{
    const char *analysis = NULL, *seed_files[8];
    const Function **sorted;
    Seed *seeds = NULL;
    size_t seed_count = 0, kept = 0;
    int seed_file_count = 0;
    bool write_listings = false;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--listing"))
            write_listings = true;
        else if (!strcmp(argv[i], "--analysis-json") && i + 1 < argc)
            analysis = argv[++i];
        else if (!strcmp(argv[i], "--seed-functions") && i + 1 < argc && seed_file_count < 8)
            seed_files[seed_file_count++] = argv[++i];
        else if (!strcmp(argv[i], "-o") && i + 1 < argc)
            out_folder = argv[++i];
        else
            fail("recomp disasm: what is %s?", argv[i]);
    }
    if (!analysis || !out_folder)
        fail("recomp disasm XBE --analysis-json FILE -o FOLDER [--seed-functions FILE]... [--listing]");

    printf("Phase 1: Reading the program...\n");
    image_load(argv[0], analysis);
    decode_start();
    for (int i = 0; i < seed_file_count; i++)
        read_seeds(seed_files[i], &seeds, &seed_count);
    if (seed_count)
        qsort(seeds, seed_count, sizeof *seeds, by_address);
    for (size_t i = 0; i < seed_count; i++) {
        if (kept && seeds[kept - 1].address == seeds[i].address)
            seeds[kept - 1].observed |= seeds[i].observed;
        else
            seeds[kept++] = seeds[i];
    }
    labels_start();

    printf("Phase 2: Decoding instructions...\n");
    for (int i = 0; i < image.section_count; i++)
        if (image.sections[i].code)
            printf("  %s: %zu instructions\n", image.sections[i].name, sweep(&image.sections[i]));
    printf("  %d jump tables\n", skip_jump_tables());

    printf("Phase 3: Finding functions...\n");
    functions_find(seeds, kept);
    printf("  %zu functions, %zu instructions\n", function_count, instruction_count);

    printf("Phase 4: Writing files...\n");
    collect_refs();
    sorted = sorted_functions();
    write_summary();
    write_functions(sorted);
    write_refs();
    write_texts();
    write_labels();
    for (int i = 0; write_listings && i < image.section_count; i++)
        if (image.sections[i].code)
            write_listing(&image.sections[i], sorted);
    return 0;
}
