/* Where the functions of the game start and end. The passes and their order are those of the
 * Python toolkit (tools/disasm/functions.py), whose comments tell what each one is for; a
 * change here has to be made there too, or the two can no longer be compared. */

#include "recomp.h"

#include <stdlib.h>
#include <string.h>

enum {
    NO_METHOD, ENTRY_POINT, PROLOGUE, PROLOGUE_ALT, CC_BOUNDARY, CALL_TARGET, CALL_SLOT, TAIL_JUMP,
    AFTER_TABLE, GAP_PROLOGUE, IMMEDIATE, SEED, SHARED_TAIL
};
static const struct {
    const char *name, *confidence;
    int rank;
} methods[] = {
    [ENTRY_POINT] = { "entry_point", "1.0", 100 },
    [PROLOGUE] = { "prologue", "0.95", 95 },
    [PROLOGUE_ALT] = { "prologue_alt", "0.95", 95 },
    [CC_BOUNDARY] = { "cc_boundary", "0.85", 85 },
    [CALL_TARGET] = { "call_target", "0.9", 90 },
    [CALL_SLOT] = { "indirect_call_slot", "0.9", 90 },
    [TAIL_JUMP] = { "tail_jump_target", "0.88", 88 },
    [AFTER_TABLE] = { "jump_table_follower", "0.85", 85 },
    [GAP_PROLOGUE] = { "gap_prologue", "0.85", 85 },
    [IMMEDIATE] = { "imm_ref_target", "0.86", 86 },
    [SEED] = { "seed_vtable_thunk", "0.95", 95 },
    [SHARED_TAIL] = { "tail_jump_alias", "0.88", 88 },
};

Function *functions;
size_t function_count;
static size_t function_room;
static Map function_numbers;
static uint8_t *candidates;     /* by address, the method that found it */
/* Entries that share the end of another function: they must not cut it in two. */
static Map aliases;

/* The functions as they were at the start of a pass, by address. */
typedef struct {
    uint32_t start, end;
} Body;
static Body *bodies;
static size_t body_count, body_room;

Label *labels;
size_t label_count;
static Map label_numbers;
Text *texts;
size_t text_count;

const char *method_name(int method)
{
    return methods[method].name;
}

const char *method_confidence(int method)
{
    return methods[method].confidence;
}

/* Labels ------------------------------------------------------------------ */

const Label *label_at(uint32_t address)
{
    uint32_t number;

    return map_get(&label_numbers, address, &number) ? &labels[number] : NULL;
}

/* The first name an address gets stays. */
static const char *add_label(uint32_t address, const char *name, const char *kind, const char *section,
                             const char *confidence)
{
    if (label_at(address))
        return label_at(address)->name;
    if (!(label_count & (label_count - 1)))
        labels = must(realloc(labels, (label_count ? 2 * label_count : 1) * sizeof *labels));
    labels[label_count].address = address;
    labels[label_count].name = strcpy(must(malloc(strlen(name) + 1)), name);
    labels[label_count].kind = kind;
    labels[label_count].section = section;
    labels[label_count].confidence = confidence;
    map_set(&label_numbers, address, (uint32_t)label_count);
    return labels[label_count++].name;
}

static void add_text(const Section *section, uint32_t start, uint32_t length)
{
    char name[48] = "str_";
    size_t used = 4;

    if (!(text_count & (text_count - 1)))
        texts = must(realloc(texts, (text_count ? 2 * text_count : 1) * sizeof *texts));
    texts[text_count++] = (Text){ section->address + start, length };
    for (uint32_t i = 0; i < length && i < 32; i++) {
        const char letter = (char)section->data[start + i];

        if (letter == ' ' || letter == '/')
            name[used++] = '_';
        else if ((letter >= '0' && letter <= '9') || (letter >= 'A' && letter <= 'Z')
                 || (letter >= 'a' && letter <= 'z') || letter == '_')
            name[used++] = letter;
    }
    name[used] = 0;
    if (used == 4)
        snprintf(name, sizeof name, "str_%08X", section->address + start);
    add_label(section->address + start, name, "string_ref", ".rdata", "0.8");
}

void labels_start(void)
{
    enum { SHORTEST = 4, LONGEST = 256 };
    char name[300];

    add_label(image.entry, "xbe_entry_point", "entry_point", ".text", "1.0");
    for (int i = 0; i < image.import_count; i++) {
        snprintf(name, sizeof name, "xbox_%s", image.imports[i].name);
        add_label(image.imports[i].address, name, "kernel_import", ".rdata", "1.0");
    }
    for (int i = 0; i < image.section_count; i++) {
        const Section *section = &image.sections[i];

        if (strcmp(section->name, ".rdata"))
            continue;
        for (uint32_t at = 0; at < section->length;) {
            const uint32_t start = at;

            while (at < section->length && at - start < LONGEST
                   && ((section->data[at] >= 0x20 && section->data[at] < 0x7F) || section->data[at] == '\t'
                       || section->data[at] == '\n' || section->data[at] == '\r'))
                at++;
            if (at - start >= SHORTEST && at < section->length && !section->data[at])
                add_text(section, start, at - start);
            at++;
        }
        break;
    }
}

/* Functions, candidates and aliases --------------------------------------- */

static void clear_functions(void)
{
    for (size_t i = 0; i < function_count; i++) {
        free(functions[i].calls.at);
        free(functions[i].callers.at);
    }
    function_count = 0;
    map_clear(&function_numbers);
    unmark_all(FUNCTION);
}

static void add_function(uint32_t start, uint32_t end, int method)
{
    const Section *section = section_at(start);
    const int count = instructions_between(start, end);
    const Insn *first = instruction(start);
    Function *function;
    char name[16];

    if (!count)
        return;
    if (function_count == function_room)
        functions = must(realloc(functions, (function_room = function_room ? 2 * function_room : 1024)
                                                * sizeof *functions));
    map_set(&function_numbers, start, (uint32_t)function_count);
    mark(start, FUNCTION);
    function = &functions[function_count++];
    memset(function, 0, sizeof *function);
    function->start = start;
    function->end = end;
    function->section = section;
    function->method = method;
    function->instructions = count;
    function->prologue = method != SHARED_TAIL && first && first->flags & PUSH && first->pushed == EBP;
    snprintf(name, sizeof name, "sub_%08X", start);
    function->name = add_label(start, name, "function", section ? section->name : "", methods[method].confidence);
}

static void add_candidate(uint32_t address, int method)
{
    uint8_t *known;

    if (!in_image(address) || marked(address, NEVER))
        return;
    known = &candidates[address - image.base];
    if (!*known || methods[method].rank > methods[*known].rank)
        *known = (uint8_t)method;
    mark(address, CANDIDATE);
}

static void add_alias(uint32_t address, uint32_t end)
{
    map_set(&aliases, address, end);
    mark(address, ALIAS);
}

static int by_start(const void *a, const void *b)
{
    const uint32_t x = ((const Body *)a)->start, y = ((const Body *)b)->start;

    return (x > y) - (x < y);
}

static void take_bodies(void)
{
    if (function_count > body_room)
        bodies = must(realloc(bodies, (body_room = 2 * function_count) * sizeof *bodies));
    body_count = function_count;
    for (size_t i = 0; i < function_count; i++)
        bodies[i] = (Body){ functions[i].start, functions[i].end };
    if (body_count > 1)
        qsort(bodies, body_count, sizeof *bodies, by_start);
}

/* The number of the body that starts here or last before here, + 1; 0 for none. */
static size_t bodies_until(uint32_t address)
{
    size_t low = 0, high = body_count;

    while (low < high) {
        const size_t middle = (low + high) / 2;

        if (bodies[middle].start <= address)
            low = middle + 1;
        else
            high = middle;
    }
    return low;
}

static const Body *body_before(uint32_t address)
{
    const size_t count = bodies_until(address);

    return count ? &bodies[count - 1] : NULL;
}

static bool is_in_body(uint32_t address)
{
    const Body *body = body_before(address);

    return body && address < body->end;
}

/* In the middle of a body, not at its start. */
static const Body *body_around(uint32_t address)
{
    const Body *body = body_before(address);

    return body && body->start < address && address < body->end ? body : NULL;
}

static uint32_t next_start(uint32_t address, uint32_t otherwise)
{
    const size_t count = bodies_until(address);

    return count < body_count ? bodies[count].start : otherwise;
}

static uint32_t section_end(const Section *section)
{
    return section->address + section->size;
}

static bool in_code(uint32_t address)
{
    const Section *section = section_at(address);

    return section && section->code;
}

static bool is_executable(uint32_t address)
{
    const Section *section = section_at(address);

    return section && section->executable;
}

/* The marked addresses in ascending order; the mark goes. */
static void take_marked(unsigned mask, List *out)
{
    out->count = 0;
    for (uint32_t i = 0; i < image.size; i++)
        if (marks[i] & mask) {
            marks[i] &= (uint16_t)~mask;
            list_add(out, image.base + i);
        }
}

static void mark_reach(uint32_t entry, uint32_t end, unsigned mask, bool whole)
{
    static List reached;

    reach(&entry, 1, entry, end, &reached);
    for (size_t i = 0; i < reached.count; i++) {
        const uint32_t size = whole ? instruction(reached.at[i])->size : 1;

        for (uint32_t j = 0; j < size; j++)
            mark(reached.at[i] + j, mask);
    }
}

/* Where a function ends --------------------------------------------------- */

/* The end of a jump table right behind a jump, with a little padding allowed; 0 for none. */
static uint32_t table_behind(uint32_t address, uint32_t upper)
{
    uint32_t end;

    for (uint32_t start = address; start < address + 16; start++)
        if (marked(start, TABLE_START) && map_get(&table_ends, start, &end) && end <= upper)
            return end;
    return 0;
}

/* As far as the code goes on, or a jump inside it leads. */
static uint32_t find_end(uint32_t start, uint32_t upper)
{
    uint32_t furthest = start, highest = start, address = start;

    while (address < upper) {
        const Insn *insn;
        uint32_t end;

        if (marked(address, TABLE_START) && map_get(&table_ends, address, &end) && end <= upper) {
            furthest = end > furthest ? end : furthest;
            address = end;
            continue;
        }
        if (!(insn = instruction(address)))
            break;
        end = address + insn->size;
        furthest = end > furthest ? end : furthest;
        if (insn->flags & (JUMP | BRANCH) && insn->flags & HAS_TARGET && insn->target >= start
            && insn->target < upper && insn->target > highest)
            highest = insn->target;
        if (insn->flags & HAS_TABLE) {
            uint32_t first = 0, target;
            const int count = table_entries(insn->table, &first);

            for (int i = 0; i < count; i++)
                if (word_at(first + 4 * (uint32_t)i, &target) && target >= start && target < upper
                    && target > highest)
                    highest = target;
        }
        if (insn->flags & JUMP) {
            const uint32_t behind = table_behind(end, upper);

            if (behind) {
                furthest = behind > furthest ? behind : furthest;
                address = behind;
                continue;
            }
        }
        if (insn->flags & (JUMP | RETURN) && end > highest)
            break;
        address = end;
    }
    return furthest;
}

static void build_functions(void)
{
    static List starts;

    starts.count = 0;
    for (uint32_t i = 0; i < image.size; i++)
        if (candidates[i])
            list_add(&starts, image.base + i);
    for (size_t i = 0; i < starts.count; i++) {
        const uint32_t start = starts.at[i];
        const Section *section = section_at(start);
        uint32_t upper = section ? section_end(section) : start + 0x100000;

        if (i + 1 < starts.count && starts.at[i + 1] < upper)
            upper = starts.at[i + 1];
        add_function(start, find_end(start, upper), candidates[start - image.base]);
    }
}

static void rebuild_functions(void)
{
    clear_functions();
    build_functions();
}

/* The first of them that is not below `address`. */
static size_t first_from(const List *sorted, uint32_t address)
{
    size_t low = 0, high = sorted->count;

    while (low < high) {
        const size_t middle = (low + high) / 2;

        if (sorted->at[middle] < address)
            low = middle + 1;
        else
            high = middle;
    }
    return low;
}

static void take_aliases(List *out)
{
    out->count = 0;
    for (size_t i = 0; i < aliases.keys.count; i++)
        list_add(out, aliases.keys.at[i]);
    list_sort(out);
}

static void take_all_starts(List *out)
{
    out->count = 0;
    for (size_t i = 0; i < body_count; i++)
        list_add(out, bodies[i].start);
    for (size_t i = 0; i < aliases.keys.count; i++)
        if (!marked(aliases.keys.at[i], FUNCTION))
            list_add(out, aliases.keys.at[i]);
    list_sort(out);
}

static void build_aliases(void)
{
    static List sorted, starts;

    take_bodies();
    take_aliases(&sorted);
    take_all_starts(&starts);
    for (size_t i = 0; i < sorted.count; i++) {
        const uint32_t address = sorted.at[i];
        const Section *section = section_at(address);
        uint32_t end = 0;

        map_get(&aliases, address, &end);
        if (marked(address, FUNCTION))
            continue;
        if (!is_in_body(address) && section) {
            /* No body around it: it is measured as one of its own. */
            const uint32_t backed = section->address
                                    + (section->size < section->file_size ? section->size : section->file_size);
            uint32_t own;
            size_t next;

            if (end > section->address + section->length)
                end = section->address + section->length;
            own = find_end(address, end);
            next = first_from(&starts, own > address + 1 ? own : address + 1);
            if (next < starts.count && starts.at[next] < end)
                end = starts.at[next];
            if (end > backed) {
                uint32_t last = backed;

                for (uint32_t at = address > backed - 14 ? address : backed - 14; at < backed; at++)
                    if (instruction(at) && at + instruction(at)->size > last)
                        last = at + instruction(at)->size;
                end = end < last ? end : last;
            }
        }
        add_function(address, end, SHARED_TAIL);
    }
}

/* Simple evidence --------------------------------------------------------- */

static void find_prologues(const Section *section)
{
    const uint8_t *data = section->data;

    for (uint32_t i = 0; i + 2 < section->length; i++) {
        const bool usual = data[i] == 0x55 && data[i + 1] == 0x8B && data[i + 2] == 0xEC;

        if (!usual && !(data[i] == 0x55 && data[i + 1] == 0x89 && data[i + 2] == 0xE5))
            continue;
        if (instruction(section->address + i))
            add_candidate(section->address + i, usual ? PROLOGUE : PROLOGUE_ALT);
        i += 2;
    }
}

static bool ends_a_function(uint32_t address)
{
    for (uint32_t back = 1; back < 8; back++) {
        const Insn *insn = instruction(address - back);

        if (insn && insn->size == back && insn->flags & (RETURN | JUMP))
            return true;
    }
    return false;
}

static void find_after_padding(const Section *section)
{
    static const Closing closing = { .tails = CANDIDATE, .indirect = INDIRECT_ANY };

    for (uint32_t i = 0; i < section->length; i++) {
        const uint32_t start = i;
        uint32_t next;

        if (section->data[i] != 0xCC)
            continue;
        while (i < section->length && section->data[i] == 0xCC)
            i++;
        if (i == section->length)
            break;
        next = section->address + i;
        if (ends_a_function(section->address + start) && instruction(next)
            && (is_prologue(next) || is_closed_body(next, next, section->address + section->length, &closing)))
            add_candidate(next, CC_BOUNDARY);
    }
}

static void find_call_targets(void)
{
    static List targets;
    int realigned = 0, refused = 0;

    targets.count = 0;
    for (size_t i = 0; i < listing.count; i++) {
        const Insn *insn = listing.at[i] == REMOVED ? NULL : instruction(listing.at[i]);

        if (insn && insn->flags & CALL && insn->flags & HAS_TARGET && in_image(insn->target)
            && !marked(insn->target, TAKEN)) {
            mark(insn->target, TAKEN);
            list_add(&targets, insn->target);
        }
    }
    unmark_all(TAKEN);
    for (size_t i = 0; i < targets.count; i++) {
        const uint32_t target = targets.at[i];

        if (!is_executable(target))
            continue;
        if (!instruction(target)) {
            if (!is_function_body(target)) {
                refused++;
                continue;
            }
            if (!decode_from(target, false))
                continue;
            realigned++;
        }
        add_candidate(target, CALL_TARGET);
    }
    if (realigned || refused)
        printf("  %d call targets the sweep stepped over, %d refused\n", realigned, refused);
}

/* A number stored where an indirect call reads its target is a function. */
static void find_call_slots(void)
{
    const size_t count = listing.count;

    for (size_t i = 0; i < count; i++) {
        const Insn *insn = listing.at[i] == REMOVED ? NULL : instruction(listing.at[i]);

        if (insn && insn->flags & CALL && insn->flags & HAS_MEMORY)
            mark(insn->memory, TAKEN);
    }
    for (size_t i = 0; i < count; i++) {
        const Insn *insn = listing.at[i] == REMOVED ? NULL : instruction(listing.at[i]);

        if (insn && insn->flags & HAS_MEMORY && insn->flags & HAS_IMMEDIATE && marked(insn->memory, TAKEN)
            && is_executable(insn->immediate)
            && (instruction(insn->immediate)
                || (is_function_body(insn->immediate) && decode_from(insn->immediate, false))))
            add_candidate(insn->immediate, CALL_SLOT);
    }
    unmark_all(TAKEN);
}

/* Jumps out of a function ------------------------------------------------- */

static bool leaves_its_body(const Insn *insn)
{
    const Body *body = body_before(insn->address);

    return body && insn->address < body->end && !(insn->target >= body->start && insn->target < body->end);
}

static bool find_branch_orphans(void)
{
    bool added = false;

    for (size_t i = 0; i < listing.count; i++) {
        const Insn *insn = listing.at[i] == REMOVED ? NULL : instruction(listing.at[i]);
        const Section *section;
        const Body *body;
        uint32_t target, tail = 0;
        bool jumps;

        if (!insn || !marked(insn->address, REACHED) || !(insn->flags & BRANCH) || !(insn->flags & HAS_TARGET)
            || marked(insn->target, ALIAS | CANDIDATE | FUNCTION) || !leaves_its_body(insn))
            continue;
        target = insn->target;
        if (is_in_body(target)) {
            if (instruction(target)) {
                add_alias(target, body_before(target)->end);
                added = true;
            }
            continue;
        }
        section = section_at(target);
        if (!section || !section->executable)
            continue;
        jumps = block_tail_jump(target, 256, &tail);
        if (!jumps && !is_returning_body(target, 256) && !is_vcall_thunk(target))
            continue;
        add_alias(target, next_start(target, section_end(section)));
        added = true;
        if (jumps && !marked(tail, ALIAS | CANDIDATE | FUNCTION) && (body = body_around(tail)))
            add_alias(tail, body->end);
    }
    return added;
}

static bool find_tail_jumps(void)
{
    static List entries, reached, before;
    bool added = false;

    take_bodies();
    entries.count = before.count = 0;
    for (size_t i = 0; i < function_count; i++)
        list_add(&entries, functions[i].start);
    for (size_t i = 0; i < table_ends.keys.count; i++) {
        uint32_t first = 0, target;
        const int count = table_entries(table_ends.keys.at[i], &first);

        for (int j = 0; j < count; j++)
            list_add(&entries, word_at(first + 4 * (uint32_t)j, &target) ? target : 0);
    }
    reach(entries.at, entries.count, 0, 0, &reached);
    for (size_t i = 0; i < reached.count; i++)
        mark(reached.at[i], REACHED);

    /* Decoding anew can take some out of the listing; they are still looked at. */
    for (size_t i = 0; i < listing.count; i++)
        if (listing.at[i] != REMOVED)
            list_add(&before, listing.at[i]);
    for (size_t i = 0; i < before.count; i++) {
        const Insn *insn = decode(before.at[i]);
        const Body *body;
        uint32_t target;

        if (!marked(insn->address, REACHED) || !(insn->flags & JUMP) || !(insn->flags & HAS_TARGET)
            || marked(insn->target, CANDIDATE | ALIAS) || !leaves_its_body(insn) || !is_executable(insn->target))
            continue;
        target = insn->target;
        if ((body = body_around(target))) {
            if (instruction(target)) {
                add_alias(target, body->end);
                added = true;
            }
            continue;
        }
        if (!instruction(target) && !(is_function_body(target) && decode_from(target, true)))
            continue;
        add_candidate(target, TAIL_JUMP);
        added = true;
    }
    added = find_branch_orphans() || added;
    unmark_all(REACHED);
    return added;
}

static void close_tail_jumps(void)
{
    for (;;) {
        build_aliases();
        if (!find_tail_jumps())
            return;
        find_call_targets();
        rebuild_functions();
    }
}

/* Addresses in data ------------------------------------------------------- */

/* Bytes of a switch's index table are small, and no function starts with such a byte. */
static bool is_byte_table(uint32_t address)
{
    const uint8_t *first = bytes_at(address, 1);

    return marked(address, BYTE_TABLE) || (first && *first < 0x0F);
}

static bool list_has(const List *list, uint32_t value)
{
    for (size_t i = 0; i < list->count; i++)
        if (list->at[i] == value)
            return true;
    return false;
}

static void forget_proven(List *proven)
{
    for (size_t i = 0; i < proven->count; i++)
        marks[proven->at[i] - image.base] &= (uint16_t)~PROVEN;
    proven->count = 0;
}

/* Closed only together with code in other gaps, which is proven the same way. */
static bool is_escaping_body(uint32_t target)
{
    static List pending, proven, escapes;
    const Closing closing = { .tails = TAIL | PROVEN, .indirect = INDIRECT_MEMORY, .escapes = &escapes };
    bool closed = true;

    pending.count = 0;
    list_add(&pending, target);
    for (int depth = 8; closed && pending.count;) {
        const uint32_t entry = pending.at[--pending.count];
        const Section *section = section_at(entry);
        const Body *body;

        if (marked(entry, PROVEN | TAIL))
            continue;
        if (depth-- <= 0 || !section || !section->code || !instruction(entry) || is_byte_table(entry)
            || body_around(entry)) {
            closed = false;
            break;
        }
        body = body_before(entry);
        escapes.count = 0;
        closed = is_closed_body(entry, body ? body->end : section->address,
                                next_start(entry, section_end(section)), &closing);
        if (closed) {
            mark(entry, PROVEN);
            list_add(&proven, entry);
            for (size_t i = 0; i < escapes.count; i++)
                list_add(&pending, escapes.at[i]);
        }
    }
    closed = closed && marked(target, PROVEN);
    forget_proven(&proven);
    return closed;
}

/* Closed once the code it jumps to at its end is. */
static bool is_tail_body(uint32_t target, bool entry_frame)
{
    static List pending, proven, visiting;
    bool closed = true;

    pending.count = visiting.count = 0;
    list_add(&pending, target);
    while (pending.count) {
        const uint32_t entry = pending.at[pending.count - 1];
        const Section *section = section_at(entry);
        Closing closing = { .tails = FUNCTION | ALIAS | PROVEN, .entry_frame = entry_frame && entry == target };
        uint32_t upper, tail;

        if (marked(entry, closing.tails)) {
            pending.count--;
            continue;
        }
        if (!section || !section->code) {
            closed = false;
            break;
        }
        upper = next_start(entry, section_end(section));
        upper = upper < section_end(section) ? upper : section_end(section);
        if (is_closed_body(entry, entry, upper, &closing)) {
            mark(entry, PROVEN);
            list_add(&proven, entry);
            pending.count--;
            continue;
        }
        if (list_has(&visiting, entry)) {
            closed = false;
            break;
        }
        list_add(&visiting, entry);
        if (!block_tail_jump(entry, upper - entry, &tail) || list_has(&visiting, tail)
            || marked(tail, closing.tails)) {
            closed = false;
            break;
        }
        list_add(&pending, tail);
    }
    closed = closed && marked(target, FUNCTION | ALIAS | PROVEN);
    forget_proven(&proven);
    return closed;
}

static bool is_in_jump_table(uint32_t address, const List *starts)
{
    const size_t next = first_from(starts, address + 1);
    uint32_t end;

    return next && map_get(&table_ends, starts->at[next - 1], &end) && address < end;
}

/* Words of data that name code. They become aliases, which cannot cut anything in two. */
static void find_table_words(void)
{
    static const Closing closing = { .tails = TAIL };
    static List targets, tables;

    take_bodies();
    tables.count = 0;
    for (size_t i = 0; i < table_ends.keys.count; i++)
        list_add(&tables, table_ends.keys.at[i]);
    list_sort(&tables);
    for (int i = 0; i < image.section_count; i++) {
        const Section *section = &image.sections[i];

        for (uint32_t at = 0; at + 3 < section->length; at += 4) {
            const uint32_t address = section->address + at;
            const uint8_t *data = section->data + at;
            const uint32_t value = (uint32_t)data[0] | (uint32_t)data[1] << 8 | (uint32_t)data[2] << 16
                                   | (uint32_t)data[3] << 24;

            if (in_code(value) && !(section->code && (is_in_body(address) || is_in_body(address + 3)
                                                      || is_in_jump_table(address, &tables))))
                mark(value, TAKEN);
        }
    }
    take_marked(TAKEN, &targets);

    unmark_all(TAIL);
    for (size_t i = 0; i < function_count; i++)
        mark(functions[i].start, TAIL);
    for (size_t i = 0; i < aliases.keys.count; i++)
        mark_reach(aliases.keys.at[i], aliases.values.at[i], TAIL, false);
    for (size_t i = 0; i < targets.count; i++) {
        const uint32_t target = targets.at[i];
        const Section *section = section_at(target);
        const Insn *first = instruction(target);
        const Body *body = body_around(target);
        uint32_t end;

        if (marked(target, FUNCTION | ALIAS)
            || ((marked(target, CLAIMED) || is_in_body(target)) && !is_tail_body(target, true)) || !first)
            continue;
        if (body) {
            end = body->end;
        } else {
            const Body *before = body_before(target);

            if (first->flags & (INT3 | NOP) || is_byte_table(target))
                continue;
            end = next_start(target, section_end(section));
            end = end < section_end(section) ? end : section_end(section);
            if (!is_closed_body(target, before ? before->end : section->address, end, &closing)
                && !is_vcall_thunk(target) && !is_escaping_body(target) && !is_tail_body(target, false))
                continue;
        }
        if (end <= target)
            continue;
        add_alias(target, end);
        mark_reach(target, end, TAIL, false);
        mark_reach(target, end, CLAIMED, true);
    }
}

/* Numbers in instructions that name code no function covers. */
static bool find_immediates(void)
{
    static const Closing closing = { 0 };
    static List targets;
    int found = 0;

    take_bodies();
    for (uint32_t i = 0; i < image.size; i++)
        if (marks[i] & CLAIMED)
            marks[i] |= REACHED;
    for (size_t i = 0; i < aliases.keys.count; i++)
        mark_reach(aliases.keys.at[i], aliases.values.at[i], REACHED, false);
    for (size_t i = 0; i < listing.count; i++) {
        const Insn *insn = listing.at[i] == REMOVED ? NULL : instruction(listing.at[i]);

        if (insn && insn->flags & HAS_IMMEDIATE && !marked(insn->immediate, FUNCTION | ALIAS | REACHED)
            && in_code(insn->immediate) && !is_in_body(insn->immediate))
            mark(insn->immediate, TAKEN);
    }
    take_marked(TAKEN, &targets);
    for (size_t i = 0; i < targets.count; i++) {
        const uint32_t target = targets.at[i];
        const Section *section = section_at(target);
        uint32_t upper = next_start(target, section_end(section)), tail;

        upper = upper < section_end(section) ? upper : section_end(section);
        if (marked(target, REACHED)
            || (instruction_over(target) && !is_prologue(target) && !is_constant_stub(target)
                && !is_vcall_thunk(target)))
            continue;
        if (!is_closed_body(target, target, upper, &closing) && !is_vcall_thunk(target)
            && !(instruction(target) && instruction(target)->flags & JUMP && is_tail_body(target, false))
            && !(tail_call_of(target, &tail) && tail != target && marked(tail, FUNCTION)))
            continue;
        if (!instruction(target) && !decode_from(target, false))
            continue;
        add_candidate(target, IMMEDIATE);
        mark_reach(target, upper, REACHED, true);
        found++;
    }
    unmark_all(REACHED);
    if (found)
        printf("  %d function address(es) taken as an immediate\n", found);
    return found > 0;
}

/* Behind a switch table --------------------------------------------------- */

/* What the compiler fills up with: int3, nop, mov edi, edi, and lea r, [r] in four lengths. */
static uint32_t skip_padding(uint32_t address)
{
    enum { MOST = 16 };
    static const struct {
        uint8_t size, bytes[7];
    } fillers[] = {
        { 7, { 0x8D, 0xA4, 0x24 } }, { 6, { 0x8D, 0x9B } }, { 4, { 0x8D, 0x64, 0x24 } }, { 3, { 0x8D, 0x49 } },
        { 2, { 0x8B, 0xFF } }, { 1, { 0xCC } }, { 1, { 0x90 } }
    };
    const uint8_t *data = bytes_at(address, MOST + 7);
    uint32_t at = 0;

    while (data && at < MOST) {
        size_t i = 0;

        /* mov edi, edi starts a function too, but never two bytes past a word. */
        while (i < sizeof fillers / sizeof *fillers
               && ((fillers[i].size == 2 && (address + at) % 4 != 2) || at + fillers[i].size > MOST + 7
                   || memcmp(data + at, fillers[i].bytes, fillers[i].size)))
            i++;
        if (i == sizeof fillers / sizeof *fillers)
            break;
        at += fillers[i].size;
    }
    return address + at;
}

/* The end of the byte table that feeds `arms` cases; 0 when it cannot be told. */
static uint32_t index_table_end(uint32_t address, uint32_t arms)
{
    enum { MOST = 1024 };
    static const uint8_t frame[] = { 0x55, 0x8B, 0xEC }, padded_frame[] = { 0x8B, 0xFF, 0x55, 0x8B, 0xEC };
    const uint8_t *data = bytes_at(address, MOST);
    const int64_t length = index_table_length(address);
    uint32_t at = 0;
    bool stopped = false;

    if (length >= 0) {
        if (!data || !length || length > MOST)
            return 0;
        for (int64_t i = 0; i < length; i++)
            if (data[i] >= arms)
                return 0;
        return address + (uint32_t)length;
    }
    for (; data && at < MOST && data[at] < arms; at++)
        if (arms > 0x0F && at
            && ((at + sizeof frame <= MOST && !memcmp(data + at, frame, sizeof frame))
                || (at + sizeof padded_frame <= MOST && !memcmp(data + at, padded_frame, sizeof padded_frame))
                || marked(address + at, CANDIDATE))) {
            stopped = true;
            break;
        }
    if (!at)
        return 0;
    address += at;
    if (arms <= 0x0F || stopped || skip_padding(address) != address
        || (address % 4 == 0 && marked(address, TABLE_START | TABLE_REF)))
        return address;
    return 0;
}

/* Past all tables and padding that follow a measured table; 0 when it cannot be told. */
static uint32_t past_switch_data(uint32_t address, uint32_t arms)
{
    for (int round = 0; round < 16; round++) {
        const uint8_t *data;
        uint32_t end;

        address = skip_padding(address);
        if (marked(address, TABLE_START) && map_get(&table_ends, address, &end)) {
            arms = (end - address) / 4;
            address = end;
            continue;
        }
        if (marked(address, TABLE_REF)) {
            const Section *section = section_at(address);
            uint32_t value;

            if (!section)
                return 0;
            for (arms = 0; arms < 512 && word_at(address + 4 * arms, &value)
                           && value - section->address < section->size;)
                arms++;
            if (!arms)
                return 0;
            address += 4 * arms;
            continue;
        }
        data = bytes_at(address, 2);
        if (!marked(address, BYTE_TABLE) && !(arms <= 0x0F && data && data[0] < arms && data[1] < arms))
            return address;
        if (!(address = index_table_end(address, arms)))
            return 0;
    }
    return 0;
}

static bool find_after_tables(void)
{
    static List tables;
    int found = 0;

    take_bodies();
    tables.count = 0;
    for (size_t i = 0; i < table_ends.keys.count; i++) {
        uint32_t first = 0, target;
        const int count = table_entries(table_ends.keys.at[i], &first);

        list_add(&tables, table_ends.keys.at[i]);
        for (int j = 0; j < count; j++)
            if (word_at(first + 4 * (uint32_t)j, &target))
                mark(target, ARM);
    }
    list_sort(&tables);
    for (size_t i = 0; i < tables.count; i++) {
        uint32_t end = 0, address;
        const uint8_t *first;
        const Insn *over;

        map_get(&table_ends, tables.at[i], &end);
        address = past_switch_data(end, (end - tables.at[i]) / 4);
        if (!address || marked(address, ARM | CANDIDATE | FUNCTION) || !(first = bytes_at(address, 1))
            || *first < 0x0F || !in_code(address) || is_in_body(address))
            continue;
        over = instruction_over(address);
        if ((over && over->address < tables.at[i] && !is_prologue(address)) || !is_function_body(address)
            || (!instruction(address) && !decode_from(address, false)))
            continue;
        add_candidate(address, AFTER_TABLE);
        found++;
    }
    unmark_all(ARM);
    if (found)
        printf("  %d function(s) right after a switch table\n", found);
    return found > 0;
}

/* Between the functions --------------------------------------------------- */

static bool sweep_gaps(bool past_padding)
{
    static const Closing closing = { .tails = CANDIDATE, .indirect = INDIRECT_ANY };
    bool added = false;

    take_bodies();
    for (size_t i = 0; i < body_count; i++)
        for (uint32_t address = bodies[i].start; address < bodies[i].end; address++)
            mark(address, REACHED);
    /* An alias in a gap covers the code it would have as a function. */
    for (size_t i = 0; i < aliases.keys.count; i++) {
        const uint32_t address = aliases.keys.at[i];
        uint32_t end = aliases.values.at[i];

        if (marked(address, FUNCTION) || is_in_body(address))
            continue;
        end = next_start(address, end) < end ? next_start(address, end) : end;
        end = find_end(address, end);
        for (uint32_t at = address; at < end; at++)
            mark(at, REACHED);
    }
    for (size_t i = 0; i < listing.count; i++) {
        const Insn *insn = listing.at[i] == REMOVED ? NULL : instruction(listing.at[i]), *first;
        uint32_t next;

        if (!insn || !(insn->flags & RETURN))
            continue;
        next = insn->address + insn->size;
        if (past_padding) {
            const uint32_t padded = skip_padding(next);

            if (padded == next || padded % 16)
                continue;
            next = padded;
        }
        if (marked(next, CANDIDATE | FUNCTION | ALIAS | REACHED) || !is_executable(next))
            continue;
        first = instruction(next);
        if (first && marked(next + first->size, TABLE_START))
            continue;
        if (!is_prologue(next) && !is_constant_stub(next)
            && !(past_padding
                 && is_closed_body(next, next, next_start(next, section_end(section_at(next))), &closing)))
            continue;
        add_candidate(next, GAP_PROLOGUE);
        added = true;
    }
    unmark_all(REACHED);
    return added;
}

static bool find_in_gaps(void)
{
    const bool padded = sweep_gaps(true);

    if (padded)
        rebuild_functions();
    return sweep_gaps(false) || padded;
}

/* The rest ---------------------------------------------------------------- */

static void find_seed_aliases(void)
{
    take_bodies();
    for (uint32_t i = 0; i < image.size; i++)
        if (candidates[i] == SEED) {
            const uint32_t address = image.base + i;
            const Body *body = body_around(address);

            if (body && !marked(address, FUNCTION | ALIAS))
                add_alias(address, body->end);
        }
}

/* Aliases can branch to code nobody claims, too. */
static void find_alias_branches(void)
{
    static List sorted, starts;
    bool added = true;

    take_bodies();
    while (added) {
        added = false;
        take_aliases(&sorted);
        take_all_starts(&starts);
        for (size_t i = 0; i < sorted.count; i++) {
            const uint32_t alias = sorted.at[i];
            uint32_t end = 0;

            map_get(&aliases, alias, &end);
            if (marked(alias, FUNCTION))
                continue;
            for (uint32_t address = alias; address < end; address++) {
                const Insn *insn = instruction(address);
                const Section *section;
                uint32_t target, tail;
                size_t next;

                if (!insn || !(insn->flags & (JUMP | BRANCH)) || !(insn->flags & HAS_TARGET))
                    continue;
                target = insn->target;
                section = section_at(target);
                if ((target >= alias && target < end) || marked(target, ALIAS | FUNCTION | CANDIDATE)
                    || is_in_body(target) || !section || !section->executable
                    || (!is_returning_body(target, 256) && !block_tail_jump(target, 256, &tail)))
                    continue;
                next = first_from(&starts, target + 1);
                add_alias(target, next < starts.count ? starts.at[next] : section_end(section));
                added = true;
            }
        }
    }
}

static void build_call_graph(void)
{
    for (size_t i = 0; i < function_count; i++) {
        Function *function = &functions[i];
        List *calls = &function->calls;
        size_t kept = 0;

        for (uint32_t address = function->start; address < function->end; address++) {
            const Insn *insn = instruction(address);

            if (insn && insn->flags & CALL && insn->flags & HAS_TARGET)
                list_add(calls, insn->target);
        }
        list_sort(calls);
        for (size_t j = 0; j < calls->count; j++)
            if (!j || calls->at[j] != calls->at[j - 1])
                calls->at[kept++] = calls->at[j];
        calls->count = kept;
        for (size_t j = 0; j < calls->count; j++) {
            uint32_t number;

            if (map_get(&function_numbers, calls->at[j], &number))
                list_add(&functions[number].callers, function->start);
        }
    }
    for (size_t i = 0; i < function_count; i++)
        list_sort(&functions[i].callers);
}

static void find_all(void)
{
    add_candidate(image.entry, ENTRY_POINT);
    for (int i = 0; i < image.section_count; i++)
        if (image.sections[i].code)
            find_prologues(&image.sections[i]);
    for (int i = 0; i < image.section_count; i++)
        if (image.sections[i].code)
            find_after_padding(&image.sections[i]);
    find_call_targets();
    find_call_slots();
    build_functions();
    close_tail_jumps();
    find_table_words();
    if (find_immediates())
        rebuild_functions();
    if (find_after_tables())
        rebuild_functions();
    if (find_in_gaps())
        rebuild_functions();
    find_table_words();
    find_seed_aliases();
    close_tail_jumps();
    find_alias_branches();
    build_aliases();
    build_call_graph();
}

static bool is_in_function(uint32_t address)
{
    for (size_t i = 0; i < function_count; i++)
        if (address >= functions[i].start && address < functions[i].end)
            return true;
    return false;
}

void functions_find(const Seed *seeds, size_t count)
{
    List accepted = { 0 };

    candidates = must(calloc(image.size, 1));
    if (count) {
        /* Once without them: whether a seed may replace what the sweep read depends on
         * whether some function holds that code. */
        find_all();
        for (size_t i = 0; i < count; i++) {
            const uint32_t address = seeds[i].address;

            if (instruction_over(address)) {
                const bool unclaimed = !is_in_function(address);

                if (!unclaimed && !seeds[i].observed && !is_prologue(address)) {
                    printf("  refused the seed %08X, inside an instruction\n", address);
                    continue;
                }
                if (!decode_from(address, unclaimed))
                    continue;
            } else if (!instruction(address)) {
                decode_from(address, false);
            }
            list_add(&accepted, address);
        }
        clear_functions();
        map_clear(&aliases);
        memset(candidates, 0, image.size);
        unmark_all(ALIAS | CANDIDATE | CLAIMED);
        for (size_t i = 0; i < accepted.count; i++)
            add_candidate(accepted.at[i], SEED);
    }
    find_all();
    free(accepted.at);
}
