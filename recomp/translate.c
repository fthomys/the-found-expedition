/* Translates the whole program: takes each function apart into blocks, follows the flags
 * through them and from caller to callee, and writes the files of the toolkit's
 * tools.recomp. Its translator.py tells why each line is the way it is. */

#include "lift.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t start, end, parameters, locals;
    const char *name, *category, *convention, *returns, *frame;
} Routine;
static Routine *routines;
static size_t routine_count;
static uint32_t *routine_at;    /* for each address its number + 1 */

static const char *game_name, *code_folder;
static Map stubs;               /* called, but no function starts there */

/* What is known about single addresses of the function that is being translated. */
enum {
    LISTED = 1 << 0, LEADER = 1 << 1, LABELLED = 1 << 2, DEFINED = 1 << 3, JUMPED_TO = 1 << 4, UNSEEN_ENTRY = 1 << 5,
    PUBLISHES = 1 << 6, CLEANS = 1 << 7
};
static uint8_t *here;
static uint32_t *place;         /* of an instruction in `listed`, + 1 */
static uint32_t *block_at;      /* the number of the block that starts there, + 1 */

static const Routine *routine(uint32_t address)
{
    return in_image(address) && routine_at[address - image.base] ? &routines[routine_at[address - image.base] - 1] : NULL;
}

static bool inside(uint32_t address)
{
    return address >= current.start && address < current.end;
}

static bool noted(uint32_t address, unsigned mask)
{
    return inside(address) && here[address - image.base] & mask;
}

static void note(uint32_t address, unsigned mask)
{
    if (inside(address))
        here[address - image.base] |= (uint8_t)mask;
}

/* What the lifter asks ---------------------------------------------------- */

const char *call_name(uint32_t address)
{
    const Routine *to = routine(address);

    if (to)
        return to->name;
    map_set(&stubs, address, 1);
    return text("sub_%08X", address);
}

bool publishes_flags(uint32_t address)
{
    return noted(address, PUBLISHES);
}

bool caller_cleans(uint32_t address)
{
    return noted(address, CLEANS);
}

/* Flags from caller to callee and back ------------------------------------ */

enum { CARRY = 1, OTHER = 2 };
/* Of functions, then of calls. */
enum {
    READS_IN = 1 << 0, PASSES_IN = 1 << 1, RETURN_LIVE = 1 << 2,
    READS_AFTER = 1 << 3, PASSES_AFTER = 1 << 4, LIVE_AFTER = 1 << 5
};
static uint8_t *crossing;
static bool every_return;

/* Where code goes before all flags are set anew. */
typedef struct {
    uint32_t key, first, count; /* its calls and jumps out in `ways` */
    uint8_t reads_bit, passes_bit;
    bool reads, returns;
} Walk;
typedef struct {
    uint32_t target, site;      /* a jump out of the function has no site */
} Way;
typedef struct {
    uint32_t start, first_call, call_count, first_tail, tail_count;
    bool tail_anywhere;
} Fact;
static struct { Walk *at; size_t count, room; } walks;
static struct { Way *at; size_t count, room; } ways;
static struct { Way *at; size_t count, room; } calls;       /* target 0: not known */
static List tails;

#define ADD(array, ...) \
    do { \
        if ((array).count == (array).room) \
            (array).at = must(realloc((array).at, ((array).room = (array).room ? 2 * (array).room : 1024) \
                                                      * sizeof *(array).at)); \
        (array).at[(array).count++] = __VA_ARGS__; \
    } while (0)

static bool crosses(uint32_t address, unsigned mask)
{
    return in_image(address) && crossing[address - image.base] & mask;
}

/* Whether that was new. */
static bool cross(uint32_t address, unsigned mask)
{
    if (!in_image(address) || crossing[address - image.base] & mask)
        return false;
    crossing[address - image.base] |= (uint8_t)mask;
    return true;
}

bool returns_flags(uint32_t address)
{
    return crosses(address, LIVE_AFTER);
}

static unsigned flags_set(const Code *code)
{
    const uint32_t kind = code->name->kind;
    const char *const name = code->name->text;

    if (is_one_of(name, "inc dec"))
        return OTHER;
    if (is_one_of(name, "stc clc cmc"))
        return CARRY;
    if (kind & (SHIFTS | ROTATES)) {
        const Op *by = &code->ops[code->count - 1];

        if (code->count < 2 || by->type != OP_NUMBER || !(by->value & 31))
            return 0;
        return kind & ROTATES ? CARRY : CARRY | OTHER;
    }
    return kind & (SETS_FLAGS | SETS_EFLAGS | FLAGS_UNDEFINED | WRITES_FLAGS | COMPARES_FLOATS | COMPARES_STRINGS)
               ? CARRY | OTHER : 0;
}

static unsigned flags_read(const Code *code)
{
    return (code->name->kind & READS_CARRY ? CARRY : 0) | (code->name->kind & READS_OTHER ? OTHER : 0);
}

static void walk_flags(uint32_t from, uint32_t key, unsigned reads_bit, unsigned passes_bit)
{
    static uint32_t *walked;    /* number of the walk * 8 + one bit for each set of unset flags */
    static struct { struct { uint32_t address; unsigned unset; } *at; size_t count, room; } pending;
    Walk walk = { .key = key, .first = (uint32_t)ways.count, .reads_bit = (uint8_t)reads_bit,
                  .passes_bit = (uint8_t)passes_bit };
    const uint32_t number = ((uint32_t)walks.count + 1) << 3;

    if (!walked)
        walked = must(calloc(image.size, sizeof *walked));
    if (walks.count >= 1u << 28)
        fail("Too many calls.");
    pending.count = 0;
    if (pending.count == pending.room)
        pending.at = must(realloc(pending.at, (pending.room = 1024) * sizeof *pending.at));
    pending.at[pending.count].address = from;
    pending.at[pending.count++].unset = CARRY | OTHER;
    while (pending.count) {
        uint32_t at = pending.at[--pending.count].address;
        unsigned unset = pending.at[pending.count].unset;

        for (;;) {
            const Code *code;
            uint32_t *seen;

            if (!noted(at, LISTED)) {
                if (at == current.end && routine(at))
                    ADD(ways, (Way){ at, 0 });
                break;
            }
            seen = &walked[at - image.base];
            if ((*seen & ~7u) != number)
                *seen = number;
            if (*seen & 1u << (unset - 1))
                break;
            *seen |= 1u << (unset - 1);
            code = code_at(at, current.end);
            if (flags_read(code) & unset) {
                walk.reads = true;
                break;
            }
            if (code->name->kind & IS_CALL) {
                if (code->has_target)
                    ADD(ways, (Way){ code->target, at });
                break;
            }
            if (code->name->kind & IS_RETURN) {
                walk.returns = true;
                break;
            }
            unset &= ~flags_set(code);
            if (!unset || code->name->kind & ENDS_CODE)
                break;
            if (code->name->kind & (IS_JUMP | IS_BRANCH)) {
                if (!code->has_target) {
                    walk.reads |= is_switch_jump(code);
                    break;
                }
                if (inside(code->target)) {
                    if (pending.count == pending.room)
                        pending.at = must(realloc(pending.at, (pending.room *= 2) * sizeof *pending.at));
                    pending.at[pending.count].address = code->target;
                    pending.at[pending.count++].unset = unset;
                } else {
                    ADD(ways, (Way){ code->target, 0 });
                }
                if (code->name->kind & IS_JUMP)
                    break;
            }
            at += code->size;
        }
    }
    walk.count = (uint32_t)ways.count - walk.first;
    ADD(walks, walk);
}

static void set_current(const Routine *of)
{
    if (!in_image(of->start) || of->end <= of->start || of->end - image.base > image.size)
        fail("%s does not lie in the program.", of->name);
    current.start = of->start;
    current.end = of->end;
    current.name = of->name;
    memset(here + (of->start - image.base), 0, of->end - of->start);
}

static void collect_facts(Fact *fact)
{
    const Code *code, *last = NULL;

    *fact = (Fact){ current.start, (uint32_t)calls.count, 0, (uint32_t)tails.count, 0, false };
    for (uint32_t at = current.start; (code = code_at(at, current.end)); at += code->size)
        note(at, LISTED);
    walk_flags(current.start, current.start, READS_IN, PASSES_IN);
    for (uint32_t at = current.start; (code = code_at(at, current.end)); at += code->size) {
        last = code;
        if (code->name->kind & IS_CALL) {
            walk_flags(at + code->size, at, READS_AFTER, PASSES_AFTER);
            ADD(calls, (Way){ code->has_target ? code->target : 0, at });
        } else if (code->name->kind & (IS_JUMP | IS_BRANCH)) {
            if (!code->has_target)
                fact->tail_anywhere |= !is_switch_jump(code);
            else if (!inside(code->target))
                list_add(&tails, code->target);
        }
    }
    if (last && routine(current.end) && !(last->name->kind & (IS_RETURN | IS_JUMP | ENDS_CODE)))
        list_add(&tails, current.end);
    fact->call_count = (uint32_t)calls.count - fact->first_call;
    fact->tail_count = (uint32_t)tails.count - fact->first_tail;
}

/* The sets only grow, so the order they are gone through in does not matter. */
static void follow_calls(void)
{
    Fact *facts = must(calloc(routine_count + 1, sizeof *facts));
    bool changed;

    for (size_t i = 0; i < routine_count; i++) {
        set_current(&routines[i]);
        collect_facts(&facts[i]);
    }
    do {
        changed = false;
        for (size_t i = 0; i < walks.count; i++) {
            const Walk *walk = &walks.at[i];
            bool reads = walk->reads, passes = walk->returns;

            for (uint32_t k = 0; k < walk->count; k++) {
                const Way *way = &ways.at[walk->first + k];
                const bool through = crosses(way->target, PASSES_IN);

                reads |= crosses(way->target, READS_IN) || (way->site && through && crosses(way->site, READS_AFTER));
                passes |= through && (!way->site || crosses(way->site, PASSES_AFTER));
            }
            if (reads)
                changed |= cross(walk->key, walk->reads_bit);
            if (passes)
                changed |= cross(walk->key, walk->passes_bit);
        }
    } while (changed);

    for (size_t i = 0; i < calls.count; i++)
        if (crosses(calls.at[i].site, READS_AFTER))
            cross(calls.at[i].site, LIVE_AFTER);
    do {
        changed = false;
        for (size_t i = 0; i < routine_count; i++) {
            const Fact *fact = &facts[i];
            const bool returns = every_return || crosses(fact->start, RETURN_LIVE);

            for (uint32_t k = 0; k < fact->call_count; k++) {
                const Way *call = &calls.at[fact->first_call + k];

                if (returns && crosses(call->site, PASSES_AFTER))
                    changed |= cross(call->site, LIVE_AFTER);
                if (!crosses(call->site, LIVE_AFTER))
                    continue;
                if (call->target) {
                    changed |= cross(call->target, RETURN_LIVE);
                } else if (!every_return) {
                    every_return = changed = true;
                }
            }
            if (returns) {
                for (uint32_t k = 0; k < fact->tail_count; k++)
                    changed |= cross(tails.at[fact->first_tail + k], RETURN_LIVE);
                if (fact->tail_anywhere && !every_return)
                    every_return = changed = true;
            }
        }
    } while (changed);
    free(facts);
}

/* Taking a function apart ------------------------------------------------- */

typedef struct {
    const Code **at;
    size_t count, room;
} Codes;
static Codes listed, kept;      /* all of the function, then what can be reached */
static Block *blocks;
static size_t block_count, block_room;
static List resync, number_refs;

static void add_code(Codes *list, const Code *code)
{
    if (list->count == list->room)
        list->at = must(realloc((void *)list->at, (list->room = list->room ? 2 * list->room : 1024) * sizeof *list->at));
    list->at[list->count++] = code;
}

/* A table between the code shifts what follows, so decoding starts again at each address
 * that is known to be the start of an instruction. */
static void list_code(void)
{
    const uint32_t start = current.start, size = current.end - start;
    uint8_t *const marks_here = here + (start - image.base);
    const Code *code;

    for (uint32_t i = 0; i < size; i++)
        marks_here[i] &= (uint8_t)~LISTED;
    for (uint32_t at = start; (code = code_at(at, current.end)); at += code->size)
        note(at, LISTED);
    list_sort(&resync);
    for (size_t i = 0; i < resync.count; i++) {
        const uint32_t point = resync.at[i];

        if (!inside(point) || noted(point, LISTED))
            continue;
        for (uint32_t back = 1; back < 16 && back <= point - start; back++)
            if (noted(point - back, LISTED) && code_at(point - back, current.end)->size > back)
                marks_here[point - back - start] &= (uint8_t)~LISTED;
        for (uint32_t at = point; (code = code_at(at, current.end)) && !noted(at, LISTED); at += code->size) {
            for (uint32_t k = 1; k < code->size; k++)
                marks_here[at + k - start] &= (uint8_t)~LISTED;
            note(at, LISTED);
        }
    }
    listed.count = 0;
    memset(place + (start - image.base), 0, size * sizeof *place);
    for (uint32_t i = 0; i < size; i++)
        if (marks_here[i] & LISTED) {
            add_code(&listed, code_at(start + i, current.end));
            place[start - image.base + i] = (uint32_t)listed.count;
        }
}

static bool jumps_anywhere(const Code *code)
{
    return code->name->kind & IS_JUMP && !code->has_target && code->count;
}

/* Addresses that code gets to without a jump that names them: numbers loaded into registers
 * where some jump goes to a register, and the words of jump tables. */
static void find_entries(const Codes *codes, List *refs, List *entries)
{
    bool to_register = false;

    refs->count = entries->count = 0;
    for (size_t i = 0; i < codes->count; i++)
        to_register |= jumps_anywhere(codes->at[i]) && codes->at[i]->ops[0].type == OP_REGISTER;
    for (size_t i = 0; i < codes->count; i++) {
        const Code *code = codes->at[i];
        const Op *from = &code->ops[1];

        if (jumps_anywhere(code)) {
            uint32_t targets[512];
            const int count = switch_targets(&code->ops[0], targets, 512);

            for (int k = 0; k < count; k++)
                if (inside(targets[k]))
                    list_add(entries, targets[k]);
        } else if (to_register && code->count >= 2 && code->ops[0].type == OP_REGISTER
                   && is_register32(code->ops[0].reg) && inside(from->value)
                   && ((from->type == OP_NUMBER && !strcmp(code->name->text, "mov"))
                       || (from->type == OP_MEMORY && !from->base && !from->index && !strcmp(code->name->text, "lea")))) {
            size_t known = 0;

            while (known < refs->count && refs->at[known] != from->value)
                known++;
            if (known == refs->count)
                list_add(refs, from->value);
        }
    }
    for (size_t i = 0; i < refs->count; i++)
        list_add(entries, refs->at[i]);
}

static void add_next(Block *block, uint32_t address)
{
    for (size_t i = 0; i < block->next_count; i++)
        if (block->next[i] == address)
            return;
    if (block->next_count == sizeof block->next / sizeof *block->next)
        fail("%08X goes on to too many places.", block->start);
    block->next[block->next_count++] = address;
}

static const Code *last_of(const Block *block)
{
    return block->code[block->count - 1];
}

static void find_blocks(const List *entries)
{
    const uint32_t stops = IS_RETURN | IS_JUMP | IS_BRANCH | IS_INTERRUPT_RETURN;

    for (uint32_t at = current.start; at < current.end; at++)
        here[at - image.base] &= (uint8_t)~LEADER;
    memset(block_at + (current.start - image.base), 0, (current.end - current.start) * sizeof *block_at);
    note(current.start, LEADER);
    for (size_t i = 0; i < entries->count; i++)
        note(entries->at[i], LEADER);
    for (size_t i = 0; i < listed.count; i++) {
        const Code *code = listed.at[i];

        if (code->name->kind & (IS_JUMP | IS_BRANCH) && code->has_target)
            note(code->target, LEADER);
        if (code->name->kind & (IS_JUMP | IS_BRANCH | IS_CALL | IS_INTERRUPT_RETURN))
            note(code->address + code->size, LEADER);
    }

    block_count = 0;
    for (size_t i = 0; i < listed.count;) {
        Block *block;
        const Code *last;
        uint32_t next;

        if (!noted(listed.at[i]->address, LEADER)) {
            i++;
            continue;
        }
        if (block_count == block_room)
            blocks = must(realloc(blocks, (block_room = block_room ? 2 * block_room : 256) * sizeof *blocks));
        block = &blocks[block_count++];
        block->start = listed.at[i]->address;
        block->code = &listed.at[i];
        block->count = block->next_count = 0;
        block_at[block->start - image.base] = (uint32_t)block_count;
        do {
            last = listed.at[i++];
            block->count++;
        } while (!(last->name->kind & stops) && i < listed.count && !noted(listed.at[i]->address, LEADER));

        next = last->address + last->size;
        if (last->name->kind & (IS_RETURN | IS_INTERRUPT_RETURN))
            continue;
        if (last->name->kind & IS_BRANCH ? inside(next) : !(last->name->kind & IS_JUMP) && noted(next, LISTED))
            add_next(block, next);
        if (last->name->kind & (IS_JUMP | IS_BRANCH) && last->has_target && inside(last->target))
            add_next(block, last->target);
    }
    for (size_t i = 0; i < block_count; i++) {
        uint32_t targets[512];
        const Code *last = last_of(&blocks[i]);
        const int count = jumps_anywhere(last) ? switch_targets(&last->ops[0], targets, 512) : 0;

        for (int k = 0; k < count; k++)
            if (inside(targets[k]) && block_at[targets[k] - image.base])
                add_next(&blocks[i], targets[k]);
    }
}

/* Leaves the blocks that can be reached; false if code has to be decoded from more places. */
static bool keep_reachable(void)
{
    static List pending;
    static bool *reached;
    static size_t room;
    const size_t known = resync.count;
    size_t left = 0;

    if (room < block_count) {
        free(reached);
        reached = must(malloc(room = block_room));
    }
    memset(reached, 0, block_count);
    pending.count = 0;
    list_add(&pending, current.start);
    for (size_t i = 0; i < number_refs.count; i++)
        list_add(&pending, number_refs.at[i]);
    while (pending.count) {
        const uint32_t address = pending.at[--pending.count];
        const uint32_t number = inside(address) ? block_at[address - image.base] : 0;

        if (!number) {
            size_t i = 0;

            while (i < resync.count && resync.at[i] != address)
                i++;
            if (i == resync.count && inside(address))
                list_add(&resync, address);
            continue;
        }
        if (reached[number - 1])
            continue;
        reached[number - 1] = true;
        for (size_t i = 0; i < blocks[number - 1].next_count; i++)
            list_add(&pending, blocks[number - 1].next[i]);
    }
    if (resync.count != known)
        return false;

    kept.count = 0;
    for (size_t i = 0; i < block_count; i++) {
        block_at[blocks[i].start - image.base] = 0;
        if (!reached[i])
            continue;
        if (left != i)
            blocks[left] = blocks[i];
        for (size_t k = 0; k < blocks[left].count; k++)
            add_code(&kept, blocks[left].code[k]);
        left++;
        block_at[blocks[left - 1].start - image.base] = (uint32_t)left;
    }
    block_count = left;
    return true;
}

static void take_apart(void)
{
    static List entries;

    resync.count = 0;
    do {
        bool more;

        do {
            list_code();
            find_entries(&listed, &number_refs, &entries);
            more = false;
            for (size_t i = 0; i < entries.count; i++) {
                size_t k = 0;

                if (noted(entries.at[i], LISTED))
                    continue;
                while (k < resync.count && resync.at[k] != entries.at[i])
                    k++;
                if (k == resync.count) {
                    list_add(&resync, entries.at[i]);
                    more = true;
                }
            }
        } while (more);
        find_blocks(&entries);
    } while (!keep_reachable());
    current.number_refs = &number_refs;
    if (!block_count)
        fail("%s has no code that can be reached.", current.name);
}

/* Flags from block to block ----------------------------------------------- */

typedef struct {
    Flags flags;
    bool known;
} State;
static struct {
    List *before;               /* the numbers of the blocks that go on to each */
    State *settled, *after;
    size_t room;
} flow;

static void grow_flow(void)
{
    if (flow.room >= block_count)
        return;
    flow.before = must(realloc(flow.before, block_room * sizeof *flow.before));
    memset(flow.before + flow.room, 0, (block_room - flow.room) * sizeof *flow.before);
    flow.settled = must(realloc(flow.settled, block_room * sizeof *flow.settled));
    flow.after = must(realloc(flow.after, block_room * sizeof *flow.after));
    flow.room = block_room;
}

/* An int3 behind int 0x2d is stepped over, unless something jumps to it. */
static bool is_stepped_over(size_t number)
{
    const Block *block = &blocks[number];
    const Code *last = last_of(block), *before = NULL;

    if (strcmp(last->name->text, "int3") || noted(last->address, JUMPED_TO))
        return false;
    if (block->count > 1)
        before = block->code[block->count - 2];
    else if (number)
        before = last_of(&blocks[number - 1]);
    return before && before->address + before->size == last->address && !strcmp(before->name->text, "int")
           && before->count && before->ops[0].type == OP_NUMBER && before->ops[0].value == 0x2D;
}

static void comes_from(uint32_t address, size_t number)
{
    const uint32_t to = inside(address) ? block_at[address - image.base] : 0;

    if (!to)
        return;
    for (size_t i = 0; i < flow.before[to - 1].count; i++)
        if (flow.before[to - 1].at[i] == number)
            return;
    list_add(&flow.before[to - 1], (uint32_t)number);
}

static void find_flow(void)
{
    grow_flow();
    for (size_t i = 0; i < block_count; i++) {
        flow.before[i].count = 0;
        flow.settled[i].known = flow.after[i].known = false;
    }
    for (size_t i = 0; i < block_count; i++) {
        const Code *last = last_of(&blocks[i]);

        for (size_t k = 0; k < blocks[i].next_count; k++)
            comes_from(blocks[i].next[k], i);
        if (last->name->kind & (IS_JUMP | IS_BRANCH) && last->has_target)
            comes_from(last->target, i);
        if (i + 1 < block_count && (!(last->name->kind & (IS_RETURN | IS_JUMP | ENDS_CODE)) || is_stepped_over(i)))
            comes_from(blocks[i + 1].start, i);
    }
}

static void no_flags(Flags *flags)
{
    memset(flags, 0, sizeof *flags);
}

static void caller_state(Flags *flags)
{
    no_flags(flags);
    flags->setter = name_of("eflags");
}

static int compared_width(const Flags *flags)
{
    const int width = op_width(&flags->ops[0]);

    return width ? width : op_width(&flags->ops[1]);
}

/* What holds whichever of the states it was. */
static void merge_flags(const Flags **states, size_t count, Flags *out)
{
    const Flags *const first = states[0];
    const bool compares = first->setter && is_one_of(first->setter->text, "cmp test") && first->count == 2;
    uint32_t family = COMPARES_SSE | COMPARES_FLOATS;
    bool equal = true, alike = true, from_result = true;

    no_flags(out);
    for (size_t i = 0; i < count; i++) {
        const Flags *state = states[i];

        if (!state->setter)
            return;
        equal &= flags_equal(state, first);
        family &= state->setter->kind;
        alike &= state->setter == first->setter && state->count == first->count
                 && compared_width(state) == compared_width(first);
        from_result &= state->setter->kind & ZERO_FROM_RESULT && state->count && state->ops[0].type == OP_REGISTER
                       && state->ops[0].reg == first->ops[0].reg;
    }
    if (equal || family) {
        *out = *first;
    } else if (compares) {
        if (alike)
            *out = *first;
    } else if (from_result) {
        out->setter = name_of("__zf_from_dest");
        out->ops[0] = first->ops[0];
        out->count = 1;
    }
}

static void flags_before(size_t number, const State *states, bool caller_flags, Flags *out)
{
    static const Flags **all;
    static size_t room;
    const List *before = &flow.before[number];
    const bool entry = blocks[number].start == current.start;
    Flags from_caller;
    size_t count = 0;

    no_flags(out);
    if (entry ? !caller_flags : !before->count)
        return;
    if (room < before->count + 1)
        all = must(realloc((void *)all, (room = 2 * before->count + 16) * sizeof *all));
    if (entry) {
        caller_state(&from_caller);
        all[count++] = &from_caller;
    }
    for (size_t i = 0; i < before->count; i++) {
        if (states[before->at[i]].known)
            all[count++] = &states[before->at[i]].flags;
        else if (!entry)
            return;
    }
    merge_flags(all, count, out);
}

/* Where code goes back, the flags of later blocks count for earlier ones too. */
static bool settle_flags(bool caller_flags)
{
    bool back = false, changed = true;

    for (size_t i = 0; i < block_count; i++)
        for (size_t k = 0; k < flow.before[i].count; k++)
            back |= flow.before[i].at[k] >= i;
    for (int pass = 0; back && changed && pass < 3; pass++) {
        changed = false;
        for (size_t i = 0; i < block_count; i++) {
            State *state = &flow.settled[i];
            Flags flags;

            flags_before(i, flow.settled, caller_flags, &flags);
            for (size_t k = 0; k < blocks[i].count; k++)
                follow_flags(blocks[i].code[k], &flags);
            if (!state->known || !flags_equal(&state->flags, &flags)) {
                /* An unknown state and one without flags are the same to the toolkit. */
                changed |= state->known || flags.setter;
                state->flags = flags;
                state->known = true;
            }
        }
    }
    return back;
}

/* Where blocks with different flags meet ---------------------------------- */

typedef struct {
    size_t at;
    const char *line;
} Insert;
static struct { Insert *at; size_t count, room; } inserts;
static const char *edge_variables;

typedef struct {
    size_t first, end;
    bool transfers;
} Range;
static struct { Range *at; size_t count, room; } ranges;
static struct { struct { size_t block; const char *variable, *condition; } *at; size_t count, room; } edges;

/* Whether an instruction in between could change what the condition is made of. */
static bool names_state(const char *condition)
{
    static const char *const others = "al bl cl dl ah bh ch dh ax bx cx dx eax ebx ecx edx si di esi edi sil dil esil "
                                      "edil sp bp esp ebp spl bpl espl ebpl LO8 HI8";
    char word[24];
    size_t length = 0;

    for (const char *at = condition;; at++) {
        const bool letter = (*at >= 'a' && *at <= 'z') || (*at >= 'A' && *at <= 'Z') || (*at >= '0' && *at <= '9')
                            || *at == '_';

        if (letter) {
            if (length < sizeof word - 1)
                word[length++] = *at;
            continue;
        }
        word[length] = 0;
        if (length && (is_one_of(word, others) || !strncmp(word, "MEM", 3) || (!strncmp(word, "xmm", 3) && length == 4)))
            return true;
        length = 0;
        if (!*at)
            return false;
    }
}

/* The first that asks for the flags the block starts with, NULL if it sets them itself. */
static const Code *first_consumer(const Block *block, bool *others_before)
{
    *others_before = false;
    for (size_t i = 0; i < block->count; i++) {
        const uint32_t kind = block->code[i]->name->kind;

        if (kind & IS_BRANCH)
            return is_one_of(block->code[i]->name->text, "jecxz jcxz loop loope loopne") ? NULL : block->code[i];
        if (kind & (IS_SETCC | IS_CMOV))
            return block->code[i];
        if (!(kind & FLAGS_STAY) || kind & (IS_JUMP | IS_CALL | IS_RETURN))
            return NULL;
        *others_before = true;
    }
    return NULL;
}

/* Each block before this one works the condition out with its own flags and leaves the
 * answer in a variable. */
static void ask_on_edges(Lines *statements, size_t number, const State *states, bool caller_flags)
{
    const Block *block = &blocks[number];
    const List *before = &flow.before[number];
    const bool entry = block->start == current.start;
    const size_t known_edges = edges.count;
    const char *variable, *asked, *from_caller = NULL;
    const Code *consumer;
    Flags flags;
    bool others_before;

    if (noted(block->start, UNSEEN_ENTRY) || (entry ? !caller_flags : !before->count))
        return;
    for (size_t i = 0; i < before->count; i++)
        if (!states[before->at[i]].known || !states[before->at[i]].flags.setter)
            return;
    consumer = first_consumer(block, &others_before);
    if (!consumer)
        return;
    variable = text("_jf_%08X", block->start);
    for (size_t i = 0; i < before->count + entry; i++) {
        const char *condition;

        if (i == before->count)
            caller_state(&flags);
        condition = condition_text(consumer->name->condition, i == before->count ? &flags : &states[before->at[i]].flags);
        if (!condition || (others_before && names_state(condition))) {
            edges.count = known_edges;
            return;
        }
        if (i == before->count)
            from_caller = condition;
        if (edges.count == edges.room)
            edges.at = must(realloc(edges.at, (edges.room = edges.room ? 2 * edges.room : 64) * sizeof *edges.at));
        edges.at[edges.count].block = i == before->count ? SIZE_MAX : before->at[i];
        edges.at[edges.count].variable = variable;
        edges.at[edges.count++].condition = condition;
    }
    asked = text("_flags /* %s", consumer->name->text);
    for (size_t i = 0; i < statements->count; i++) {
        const char *line = statements->at[i], *found = strstr(line, asked);

        if (!found)
            continue;
        statements->at[i] = text("%.*s%s%s", (int)(found - line), line, variable, found + strlen("_flags"));
        edge_variables = text("%s%s%s = %s", edge_variables ? edge_variables : "", edge_variables ? ", " : "", variable,
                              from_caller ? text("(%s) ? 1 : 0", from_caller) : "0");
        return;
    }
    edges.count = known_edges;
}

static void place_edges(Lines *lines)
{
    inserts.count = 0;
    for (size_t i = 0; i < edges.count; i++) {
        const Range *range = edges.at[i].block == SIZE_MAX ? NULL : &ranges.at[edges.at[i].block];

        if (range && range->end > range->first)
            ADD(inserts, (Insert){ range->end - range->transfers,
                                   text("    %s = (%s) ? 1 : 0; /* flags of this edge */", edges.at[i].variable,
                                        edges.at[i].condition) });
    }
    /* From the bottom up, so that the places above stay true. */
    for (size_t i = 1; i < inserts.count; i++)
        for (size_t k = i; k && inserts.at[k - 1].at < inserts.at[k].at; k--) {
            const Insert other = inserts.at[k];

            inserts.at[k] = inserts.at[k - 1];
            inserts.at[k - 1] = other;
        }
    for (size_t i = 0; i < inserts.count; i++)
        put_at(lines, inserts.at[i].at, inserts.at[i].line);
    if (!edge_variables)
        return;
    for (size_t i = 0; i < lines->count; i++)
        if (strstr(lines->at[i], "fallback flag var")) {
            put_at(lines, i + 1, text("    int %s; /* per-edge flags of joins */", edge_variables));
            return;
        }
}

/* Writing one function ---------------------------------------------------- */

static const char *const float_macros[] = {
    "    #define fp_push(v) do { double _fp_value = (v); \\",
    "        g_fp_top = (g_fp_top + 7u) & 7u; \\",
    "        g_fp_stack[g_fp_top] = _fp_value; } while (0)",
    "    #define fp_pop() (g_fp_top = (g_fp_top + 1u) & 7u)",
    "    #define fp_top() g_fp_stack[g_fp_top]",
    "    #define fp_st(i) g_fp_stack[(g_fp_top + (i)) & 7u]",
    "    #define fp_st1() fp_st(1)",
};
static const char *const float_undefs[] = {
    "    #undef fp_push", "    #undef fp_pop", "    #undef fp_top", "    #undef fp_st", "    #undef fp_st1",
};

static bool code_is(size_t number, const char *name, const char *operands)
{
    return number < kept.count && !strcmp(kept.at[number]->name->text, name)
           && !strcmp(kept.at[number]->operands, operands);
}

static bool needs_carry(void)
{
    const Name *setter = NULL;
    bool repeated = false;

    for (size_t i = 0; i < kept.count; i++) {
        const Name *name = kept.at[i]->name;

        if (name->kind & NEEDS_CARRY)
            return true;
        if (name->kind & READS_CARRY
            && (repeated || (setter && (setter->kind & (TRACKS_CARRY | CHANGES_BIT)
                                        || is_one_of(setter->text, "inc dec rol ror")))))
            return true;
        if (setter && is_one_of(setter->text, "shl sal"))
            switch (name->condition) {
            case CC_O: case CC_NO: case CC_L: case CC_GE: case CC_LE: case CC_G: return true;
            default: break;
            }
        if (name->kind & (SETS_FLAGS | SETS_EFLAGS)) {
            setter = name;
            repeated = false;
        } else if (compares_repeated(kept.at[i])) {
            setter = NULL;
            repeated = true;
        } else if (name->kind & FLAGS_UNDEFINED || !strcmp(name->text, "popfd")) {
            setter = NULL;
            repeated = false;
        }
    }
    return false;
}

/* What of the function is known before its blocks are written. */
typedef struct {
    bool ebp, floats, conditions, compares, sse_compares;
} Uses;

static bool names_ebp(const Op *op)
{
    const int regs[] = { op->type == OP_REGISTER ? op->reg : 0, op->type == OP_MEMORY ? op->base : 0,
                         op->type == OP_MEMORY ? op->index : 0 };

    for (int i = 0; i < 3; i++)
        if (regs[i] && is_one_of(register_name(regs[i]), "ebp bp"))
            return true;
    return false;
}

static Uses find_uses(bool falls_through)
{
    Uses uses = { .ebp = falls_through };

    for (size_t i = 0; i < kept.count; i++) {
        const Code *code = kept.at[i];
        const uint32_t kind = code->name->kind;
        const char *name = code->name->text, *plain = strncmp(name, "lock ", 5) ? name : name + 5;

        for (int k = 0; k < code->count; k++)
            uses.ebp |= names_ebp(&code->ops[k]);
        uses.ebp |= is_one_of(name, "leave pushal pushad popal popad") || kind & IS_CALL
                    || (kind & IS_JUMP && !(code->has_target && code->target))
                    || (kind & (IS_JUMP | IS_BRANCH) && code->has_target && !inside(code->target));
        uses.floats |= *name == 'f';
        uses.conditions |= kind & (IS_BRANCH | IS_SETCC | IS_CMOV) || strstr(name, "cmps") || strstr(name, "scas");
        uses.compares |= is_one_of(name, "cmp test bsf bsr inc dec imul mul sahf") || kind & COMPARES_FLOATS
                         || is_one_of(plain, "cmpxchg cmpxchg8b") || name_of(plain)->kind & KEEPS_RESULT;
        uses.sse_compares |= (kind & COMPARES_SSE) != 0;
    }
    return uses;
}

/* Which calls, returns and jumps out of the function take flags along; also whether going on
 * into the next function does. */
static bool find_publishing(const Routine *next)
{
    const bool returns = every_return || crosses(current.start, RETURN_LIVE);

    for (size_t i = 0; i < kept.count; i++) {
        const Code *code = kept.at[i];
        const uint32_t kind = code->name->kind;
        bool carries = false;

        if (kind & IS_CALL)
            carries = code->has_target && (crosses(code->target, READS_IN)
                                           || (crosses(code->target, PASSES_IN) && crosses(code->address, LIVE_AFTER)));
        else if (kind & IS_RETURN)
            carries = returns;
        else if (kind & (IS_JUMP | IS_BRANCH) && !code->has_target)
            carries = returns && !is_switch_jump(code);
        else if (kind & (IS_JUMP | IS_BRANCH))
            carries = !inside(code->target) && (crosses(code->target, READS_IN)
                                                || (returns && crosses(code->target, PASSES_IN)));
        if (carries)
            note(code->address, PUBLISHES);
        current.needs_carry |= carries;
    }
    return next && (crosses(next->start, READS_IN) || (returns && crosses(next->start, PASSES_IN)));
}

static void write_head(Lines *lines, const Routine *of, const Uses *uses, bool caller_flags)
{
    const bool prologue = code_is(0, "push", "ebp") && code_is(1, "mov", "ebp, esp");

    put(lines, "/**");
    put(lines, text(" * %s", of->name));
    put(lines, text(" * Original: 0x%08X - 0x%08X (%u bytes, %zu insns)", of->start, of->end, of->end - of->start,
                    kept.count));
    if (strcmp(of->category, "unknown"))
        put(lines, text(" * Category: %s", of->category));
    put(lines, text(" * CC: %s, %u params, returns %s", of->convention, of->parameters, of->returns));
    put(lines, !strcmp(of->frame, "ebp_frame") ? text(" * Frame: EBP-based (%u bytes locals)", of->locals)
                                               : text(" * Frame: %s", of->frame));
    put(lines, " */");
    put(lines, text("void %s(void)", of->name));
    put(lines, "{");
    if (uses->ebp) {
        put(lines, "    uint32_t ebp = 0;");
        put(lines, prologue ? "    ebp = g_ebp;  /* prologue saves caller's frame */"
                            : "    ebp = g_ebp;  /* frameless: caller's frame */");
    }
    if (uses->conditions)
        put(lines, "    int _flags = 0; /* fallback flag var */");
    if (uses->compares) {
        put(lines, "    uint32_t _fa = 0, _fb = 0;");
        put(lines, "    int32_t _fas = 0, _fbs = 0;");
        put(lines, "    (void)_fa; (void)_fb; (void)_fas; (void)_fbs;");
    }
    if (uses->sse_compares) {
        put(lines, "    double _fca = 0.0, _fcb = 0.0;");
        put(lines, "    (void)_fca; (void)_fcb;");
    }
    if (current.needs_carry)
        put(lines, caller_flags ? "    int _cf = g_eflags & 1u; /* carry flag */" : "    int _cf = 0; /* carry flag */");
    for (size_t i = 0; uses->floats && i < sizeof float_macros / sizeof *float_macros; i++)
        put(lines, float_macros[i]);
    if (uses->ebp && !prologue && !strcmp(of->frame, "fpo_leaf"))
        put(lines, "    ebp = g_seh_ebp; /* fpo_leaf: inherit caller's frame */");
    put(lines, "");
}

static void find_labels(void)
{
    static List refs, entries;

    for (size_t i = 0; i < block_count; i++)
        for (size_t k = 0; k < blocks[i].next_count; k++)
            note(blocks[i].next[k], LABELLED);
    for (size_t i = 0; i < number_refs.count; i++)
        note(number_refs.at[i], LABELLED | UNSEEN_ENTRY);
    find_entries(&kept, &refs, &entries);
    for (size_t i = 0; i < entries.count; i++)
        note(entries.at[i], LABELLED);
    for (size_t i = 0; i < kept.count; i++) {
        const Code *code = kept.at[i];
        uint32_t targets[512];
        const int count = jumps_anywhere(code) ? switch_targets(&code->ops[0], targets, 512) : 0;

        for (int k = 0; k < count; k++)
            note(targets[k], UNSEEN_ENTRY);
        if (code->name->kind & (IS_JUMP | IS_BRANCH) && code->has_target)
            note(code->target, LABELLED | JUMPED_TO);
        if (code->name->kind & IS_CALL && i + 1 < kept.count && code->address + code->size == kept.at[i + 1]->address) {
            const Code *next = kept.at[i + 1];

            if (!strcmp(next->name->text, "add") && next->count == 2 && next->ops[0].type == OP_REGISTER
                && next->ops[0].reg == reg_esp && next->ops[1].type == OP_NUMBER && next->ops[1].value)
                note(code->address, CLEANS);
        }
    }
}

static bool starts_with(const char *line, const char *with)
{
    return !strncmp(line, with, strlen(with));
}

static const char *after_blanks(const char *line)
{
    return line + strspn(line, " ");
}

static bool ends_arguments(const char *line)
{
    return starts_with(line, "loc_") || strstr(line, "goto ") || strstr(line, "RECOMP_ICALL") || strstr(line, "return;")
           || starts_with(line, "if (") || starts_with(line, "POP32(");
}

/* An indirect call that fails puts esp back to where it was before its arguments. */
static void keep_stack_at_calls(const Lines *lines, Lines *out)
{
    static const char *const registers[] = { "ebx", "esi", "edi", "ebp" };
    static bool *opens;
    static size_t room;
    const char *saves[4];
    size_t save_count = 0, call_count = 0;

    out->count = 0;
    if (room < lines->count)
        opens = must(realloc(opens, room = 2 * lines->count));
    memset(opens, 0, lines->count);
    for (size_t i = 0; i < lines->count; i++)
        call_count += strstr(lines->at[i], "RECOMP_ICALL_SAFE") != NULL;
    for (size_t r = 0; call_count && r < 4; r++) {
        const char *push = text("PUSH32(esp, %s)", registers[r]), *pop = text("POP32(esp, %s)", registers[r]);
        size_t pushes = 0, pops = 0;

        for (size_t i = 0; i < lines->count; i++) {
            pushes += strstr(lines->at[i], push) != NULL;
            pops += strstr(lines->at[i], pop) != NULL;
        }
        if (pushes && pushes <= pops)
            saves[save_count++] = push;
    }
    for (size_t i = 0; call_count && i < lines->count; i++) {
        size_t first = i;

        if (!strstr(lines->at[i], "RECOMP_ICALL_SAFE"))
            continue;
        for (size_t k = i; k-- > 0;) {
            const char *line = after_blanks(lines->at[k]);
            bool save = false;

            if (!*line)
                continue;
            for (size_t s = 0; s < save_count; s++)
                save |= starts_with(line, saves[s]);
            if (save || strstr(line, "/* call 0x"))
                break;
            if (starts_with(line, "PUSH32(esp,"))
                first = k;
            else if (ends_arguments(line))
                break;
        }
        opens[first] = true;
    }
    for (size_t i = 0; i < lines->count; i++) {
        const char *line = lines->at[i];
        const int indent = (int)(after_blanks(line) - line);

        if (opens[i])
            put(out, text("%.*s{ uint32_t _icall_esp = g_esp;", indent, line));
        put(out, line);
        if (call_count && strstr(line, "RECOMP_ICALL_SAFE"))
            put(out, text("%.*s}", indent, line));
    }
}

static void close_jumps(Lines *lines)
{
    size_t last = lines->count;

    for (size_t i = 0; i < lines->count; i++) {
        const char *line = lines->at[i], *jump = strstr(line, "goto loc_");
        uint32_t target;

        if (!jump)
            continue;
        target = (uint32_t)strtoul(jump + strlen("goto loc_"), NULL, 16);
        if (!noted(target, DEFINED))
            lines->at[i] = text("%.*s(void)0; /* goto loc_%08X - dead code, label not in function */%s",
                                (int)(jump - line), line, target, jump + strlen("goto loc_00000000;"));
    }
    /* A label has to have something behind it. */
    while (last--) {
        const char *line = after_blanks(lines->at[last]);
        const size_t length = strlen(line);

        if (!length || (starts_with(line, "/*") && length >= 4 && !strcmp(line + length - 2, "*/")))
            continue;
        if (starts_with(line, "loc_"))
            put_at(lines, last + 1, "    (void)0;");
        return;
    }
}

static const Lines *translate(const Routine *of)
{
    static Lines lines, statements, done;
    const bool caller_flags = crosses(of->start, READS_IN);
    const Routine *next = NULL;
    const Code *last;
    bool back, publishes_at_end;
    Uses uses;

    text_clear();
    lines.count = edges.count = ranges.count = 0;
    edge_variables = NULL;
    set_current(of);
    take_apart();
    find_labels();
    last = kept.at[kept.count - 1];
    if (!(last->name->kind & (IS_RETURN | IS_JUMP | ENDS_CODE)))
        next = routine(of->end);
    uses = find_uses(next != NULL);
    current.publishes_ebp = uses.ebp;
    current.needs_carry = needs_carry();
    publishes_at_end = find_publishing(next);
    current.needs_carry |= publishes_at_end;
    write_head(&lines, of, &uses, caller_flags);

    find_flow();
    back = settle_flags(caller_flags);
    for (size_t i = 0; i < block_count; i++) {
        const State *const states = back ? flow.settled : flow.after;
        const Block *block = &blocks[i];
        const size_t first = lines.count + (noted(block->start, LABELLED) || block->start == of->start);
        const bool transfers = last_of(block)->name->kind & (IS_JUMP | IS_BRANCH | IS_RETURN);
        Flags flags;
        bool unknown;

        if (first > lines.count) {
            put(&lines, text("loc_%08X: ;", block->start));
            note(block->start, DEFINED);
        }
        flags_before(i, states, caller_flags, &flags);
        unknown = !flags.setter;
        statements.count = 0;
        lift_block(&statements, block, &flags);
        flow.after[i].flags = flags;
        flow.after[i].known = true;
        if (unknown)
            ask_on_edges(&statements, i, states, caller_flags);
        for (size_t k = 0; k < statements.count; k++)
            put(&lines, text("    %s", statements.at[k]));
        ADD(ranges, (Range){ first, lines.count, transfers });
        put(&lines, "");
    }
    place_edges(&lines);
    if (next) {
        statements.count = 0;
        if (publishes_at_end)
            publish_flags(&statements, &flow.after[block_count - 1].flags, "flags across call boundary");
        for (size_t k = 0; k < statements.count; k++)
            put(&lines, text("    %s", statements.at[k]));
        put(&lines, text("    g_seh_ebp = ebp; %s(); return; /* fallthrough 0x%08X */", call_name(next->start),
                         next->start));
        put(&lines, "");
    }
    keep_stack_at_calls(&lines, &done);
    close_jumps(&done);
    for (size_t i = 0; uses.floats && i < sizeof float_undefs / sizeof *float_undefs; i++)
        put(&done, float_undefs[i]);
    put(&done, "}");
    return &done;
}

/* Files ------------------------------------------------------------------- */

static FILE *create(const char *name)
{
    char path[2048];
    FILE *file;

    snprintf(path, sizeof path, "%s/%s", code_folder, name);
    if (!(file = fopen(path, "wb")))
        fail("Cannot write %s.", path);
    setvbuf(file, NULL, _IOFBF, 1 << 20);
    return file;
}

static void finish(FILE *file, const char *name)
{
    if (ferror(file) | fclose(file))
        fail("Cannot write %s/%s.", code_folder, name);
}

static void write_code(size_t per_file)
{
    for (size_t first = 0, number = 0; first < routine_count; first += per_file, number++) {
        const size_t end = first + per_file < routine_count ? first + per_file : routine_count;
        char name[32];
        FILE *file;

        snprintf(name, sizeof name, "recomp_%04zu.c", number);
        file = create(name);
        fprintf(file, "/**\n * %s - Recompiled code chunk %zu\n * Functions: %zu (0x%08X - 0x%08X)\n */\n\n"
                      "#define RECOMP_GENERATED_CODE\n#include \"recomp_funcs.h\"\n#include <math.h>\n",
                game_name, number, end - first, routines[first].start, routines[end - 1].start);
        for (size_t i = first; i < end; i++) {
            const Lines *lines = translate(&routines[i]);

            fputc('\n', file);
            for (size_t k = 0; k < lines->count; k++) {
                fputs(lines->at[k], file);
                fputc('\n', file);
            }
        }
        finish(file, name);
    }
}

static void write_header(void)
{
    static const char name[] = "recomp_funcs.h";
    FILE *file = create(name);

    fprintf(file, "/**\n * %s - Recompiled Function Declarations\n * %zu functions, auto-generated by tools/recomp\n"
                  " */\n\n#ifndef RECOMP_FUNCS_H\n#define RECOMP_FUNCS_H\n\n#include \"recomp_types.h\"\n\n",
            game_name, routine_count);
    for (size_t i = 0; i < routine_count; i++)
        fprintf(file, "void %s(void);\n", routines[i].name);
    if (stubs.keys.count)
        fputs("\n/* Unresolved call targets (stubbed) */\n", file);
    for (size_t i = 0; i < stubs.keys.count; i++)
        fprintf(file, "void sub_%08X(void);\n", stubs.keys.at[i]);
    fputs("\n#endif /* RECOMP_FUNCS_H */\n", file);
    finish(file, name);
}

/* The bytes of arguments its first return takes off the stack. */
static uint32_t bytes_returned(uint32_t address)
{
    const Code *code;

    for (int i = 0; i < 48 && (code = code_at(address, 0xFFFFFFFFu)); i++, address += code->size) {
        if (!i && !strcmp(code->name->text, "pop"))
            fail("%08X: a stub that restores registers is something only the toolkit writes.", address);
        if (code->name->kind & (IS_CALL | IS_JUMP))
            return 0;
        if (code->name->kind & IS_RETURN)
            return code->count ? code->ops[0].value : 0;
    }
    return 0;
}

static void write_stubs(void)
{
    static const char name[] = "recomp_stubs_unresolved.c";
    static const char *const text_of_toolkit[] = {
        " * detected as functions - typically mid-function entry points.",
        " * Auto-generated by tools/recomp.",
        " */",
        "",
        "#define RECOMP_GENERATED_CODE",
        "#include \"recomp_funcs.h\"",
        "#include <math.h>",
        "",
        "/* A target inside another function is that function's code entered",
        " * at the target (entry_stub). The rest: each stub consumes the return address its caller pushed,",
        " * exactly as a real 'ret' would. An empty body leaves esp 4 bytes",
        " * low, and the caller then reads every subsequent stack slot off by",
        " * one - which surfaces far from here, as corrupted callee-saved",
        " * registers or a garbage local. Args are not popped: the callee's",
        " * stdcall byte count is read from the target's own bytes where",
        " * they end in a `ret N` -- guessing cdecl there silently walks",
        " * esp off by N on every call. */",
        "",
        "#include <stdio.h>",
        "#include <stdlib.h>",
        "",
        "static int recomp_stub_log_on(void)",
        "{",
        "    static int on = -1;",
        "    if (on < 0) {",
        "        const char *e = getenv(\"RECOMP_STUB_LOG\");",
        "        on = e && *e && *e != '0';",
        "    }",
        "    return on;",
        "}",
        "",
        "#define RECOMP_STUB_HIT(va) do { static int _seen; \\",
        "    if (!_seen && recomp_stub_log_on()) { _seen = 1; \\",
        "        fprintf(stderr, \"[STUB] unresolved 0x%08X reached, \" \\",
        "                \"return 0x%08X esp 0x%08X\\n\", (unsigned)(va), \\",
        "                (unsigned)MEM32(g_esp), (unsigned)g_esp); \\",
        "        fflush(stderr); } } while (0)",
        "",
    };
    FILE *file;

    if (!stubs.keys.count)
        return;
    file = create(name);
    fprintf(file, "/**\n * Unresolved call target stubs\n * %zu addresses called by translated code but not\n",
            stubs.keys.count);
    for (size_t i = 0; i < sizeof text_of_toolkit / sizeof *text_of_toolkit; i++)
        fprintf(file, "%s\n", text_of_toolkit[i]);
    for (size_t i = 0; i < stubs.keys.count; i++) {
        const uint32_t address = stubs.keys.at[i], bytes = bytes_returned(address);

        fprintf(file, "void sub_%08X(void) { RECOMP_STUB_HIT(0x%08Xu); g_esp += %u; /* 0x%08X: ", address, address,
                4 + bytes, address);
        fprintf(file, bytes ? "ret %u */ }\n" : "not detected */ }\n", bytes);
    }
    finish(file, name);
}

static void write_dispatch(void)
{
    static const char name[] = "recomp_dispatch.c";
    static const char *const table_and_comment[] = {
        "/* ----------------------------------------------------------------",
        " * Flat, directly-indexed dispatch.",
        " *",
        " * Microsoft's recompiler resolves an indirect branch with a single",
        " * `jmp qword ptr [r9 + r8*8]` -- one indexed load off a table keyed",
        " * by guest address, no compare and no miss path. This is that, in C.",
        " *",
        " * The binary search below is still here and still correct. It runs",
        " * ~log2(n) iterations per indirect call, which for this title is",
    };
    static const char *const more_comment[] = {
        " * vtable. The flat table turns that into a bounds check and a load.",
        " *",
        " * Costs 8 bytes per byte of guest code span. Allocated with calloc so",
        " * the untouched middle stays uncommitted rather than resident.",
        " *",
        " * recomp_dispatch_init() is optional by design: if it is never called,",
        " * or the allocation fails, recomp_lookup silently keeps using the",
        " * binary search. Nothing else in the program has to know. That is also",
        " * why this does not pre-fill manual overrides -- they cannot be",
        " * enumerated portably, so RECOMP_ICALL still consults",
        " * recomp_lookup_manual first and this only replaces the search it used",
        " * to fall through to. Behaviour is identical by construction.",
        " * ---------------------------------------------------------------- */",
        "",
    };
    static const char *const functions_of_toolkit[] = {
        "static recomp_func_t *g_flat_table = NULL;",
        "",
        "int recomp_dispatch_init(void)",
        "{",
        "    size_t i;",
        "    if (g_flat_table) return 1;          /* already built */",
        "    if (!g_flat_span) return 0;",
        "    g_flat_table = (recomp_func_t *)calloc(g_flat_span,",
        "                                           sizeof(recomp_func_t));",
        "    if (!g_flat_table) return 0;         /* keep the binary search */",
        "    for (i = 0; i < g_recomp_table_size; i++) {",
        "        g_flat_table[g_recomp_table[i].xbox_va - g_flat_base] =",
        "            g_recomp_table[i].func;",
        "    }",
        "    return 1;",
        "}",
        "",
        "size_t recomp_dispatch_flat_bytes(void)",
        "{",
        "    return g_flat_table ? (size_t)g_flat_span * sizeof(recomp_func_t) : 0;",
        "}",
        "",
        "/* Flat index when built, binary search otherwise. */",
        "recomp_func_t recomp_lookup(uint32_t xbox_va)",
        "{",
        "    size_t lo, hi;",
        "    if (g_flat_table) {",
        "        uint32_t off = xbox_va - g_flat_base;",
        "        /* Unsigned: a VA below the base wraps to a huge offset and is",
        "         * rejected by the same compare, so no separate lower bound. */",
        "        return (off < g_flat_span) ? g_flat_table[off] : NULL;",
        "    }",
        "    lo = 0; hi = g_recomp_table_size;",
        "    while (lo < hi) {",
        "        size_t mid = lo + (hi - lo) / 2;",
        "        if (g_recomp_table[mid].xbox_va < xbox_va)",
        "            lo = mid + 1;",
        "        else if (g_recomp_table[mid].xbox_va > xbox_va)",
        "            hi = mid;",
        "        else",
        "            return g_recomp_table[mid].func;",
        "    }",
        "    return NULL;",
        "}",
        "",
        "/* Get the number of registered functions */",
        "size_t recomp_get_count(void)",
        "{",
        "    return g_recomp_table_size;",
        "}",
        "",
        "/* Call all registered functions (for bulk testing) */",
        "size_t recomp_call_all(void)",
        "{",
        "    size_t i;",
        "    for (i = 0; i < g_recomp_table_size; i++) {",
        "        g_recomp_table[i].func();",
        "    }",
        "    return g_recomp_table_size;",
        "}",
    };
    const uint32_t first = routines[0].start, last = routines[routine_count - 1].start;
    FILE *file = create(name);
    int steps = 0;

    while (routine_count >> steps)
        steps++;
    fprintf(file, "/**\n * %s - Recompiled Function Dispatch Table\n * Maps %zu Xbox VAs to translated function"
                  " pointers.\n * Auto-generated by tools/recomp\n */\n\n#define RECOMP_DISPATCH_H\n"
                  "#include \"recomp_funcs.h\"\n#include <stddef.h>\n#include <stdlib.h>\n\n"
                  "/* Generic function pointer type */\ntypedef void (*recomp_func_t)(void);\n\ntypedef struct {\n"
                  "    uint32_t xbox_va;\n    recomp_func_t func;\n} recomp_entry_t;\n\n"
                  "static const recomp_entry_t g_recomp_table[] = {\n",
            game_name, routine_count);
    for (size_t i = 0; i < routine_count; i++)
        fprintf(file, "    { 0x%08Xu, (recomp_func_t)%s },\n", routines[i].start, routines[i].name);
    fprintf(file, "};\n\nstatic const size_t g_recomp_table_size = %zu;\n\n", routine_count);
    for (size_t i = 0; i < sizeof table_and_comment / sizeof *table_and_comment; i++)
        fprintf(file, "%s\n", table_and_comment[i]);
    fprintf(file, " * about %d branches every time the game calls through a\n", steps);
    for (size_t i = 0; i < sizeof more_comment / sizeof *more_comment; i++)
        fprintf(file, "%s\n", more_comment[i]);
    fprintf(file, "static const uint32_t g_flat_base = 0x%08Xu;\nstatic const uint32_t g_flat_span = 0x%08Xu;\n", first,
            last - first + 1);
    for (size_t i = 0; i < sizeof functions_of_toolkit / sizeof *functions_of_toolkit; i++)
        fprintf(file, "%s\n", functions_of_toolkit[i]);
    finish(file, name);
}

/* Reading what the stages before found ------------------------------------ */

static int by_start(const void *a, const void *b)
{
    const uint32_t x = ((const Routine *)a)->start, y = ((const Routine *)b)->start;

    return (x > y) - (x < y);
}

static const char *text_or(const Json *json, const char *name, const char *otherwise)
{
    const char *found = json_text(json, name);

    return found ? found : otherwise;
}

static void read_routines(const char *path)
{
    const Json *all = json_read(path);
    size_t room = 0;

    for (const Json *json = all->first; json; json = json->next) {
        Routine *next;

        if (routine_count == room)
            routines = must(realloc(routines, (room = room ? 2 * room : 4096) * sizeof *routines));
        next = &routines[routine_count++];
        *next = (Routine){ .start = json_number(json, "start"), .end = json_number(json, "end"),
                           .name = json_text(json, "name"), .category = "unknown", .convention = "cdecl",
                           .returns = "int_or_void", .frame = "fpo_leaf" };
        if (!next->name || json_find(json, "wrapper_name")
            || (strncmp(next->name, "sub_", 4) && strcmp(next->name, "xbe_entry_point")))
            fail("%08X has a name that only the toolkit translates.", next->start);
        if (!in_image(next->start))
            fail("%s does not lie in the program.", next->name);
    }
    if (!routine_count)
        fail("%s names no functions.", path);
    qsort(routines, routine_count, sizeof *routines, by_start);
    for (size_t i = 0; i < routine_count; i++)
        routine_at[routines[i].start - image.base] = (uint32_t)i + 1;
}

static Routine *routine_of(const Json *json, const char *field)
{
    return (Routine *)routine(json_number(json, field));
}

static void read_details(const char *identified, const char *abi)
{
    if (identified)
        for (const Json *json = json_read(identified)->first; json; json = json->next) {
            Routine *of = routine_of(json, "start");

            if (json_find(json, "source_file"))
                fail("%s: source files are something only the toolkit names.", identified);
            if (of)
                of->category = text_or(json, "category", "unknown");
        }
    if (abi)
        for (const Json *json = json_read(abi)->first; json; json = json->next) {
            Routine *of = routine_of(json, "address");

            if (!of)
                continue;
            of->convention = text_or(json, "calling_convention", "cdecl");
            of->returns = text_or(json, "return_hint", "int_or_void");
            of->frame = text_or(json, "frame_type", "fpo_leaf");
            of->parameters = json_number(json, "estimated_params");
            of->locals = json_number(json, "stack_frame_size");
        }
}

static bool holds(const uint8_t *bytes, uint32_t size, const char *wanted, uint32_t length)
{
    for (uint32_t i = 0; i + length <= size; i++)
        if (!memcmp(bytes + i, wanted, length))
            return true;
    return false;
}
#define HOLDS(wanted) holds(bytes, size, wanted, sizeof wanted - 1)

/* Helpers of Microsoft's C library that work on the frame of who calls them, by their bytes. */
static void find_helpers(void)
{
    for (size_t i = 0; i < routine_count; i++) {
        const uint32_t start = routines[i].start, size = routines[i].end - start;
        const uint8_t *bytes = size <= 512 ? bytes_at(start, size) : NULL;

        if (!bytes)
            continue;
        if (size <= 128 && HOLDS("\x64\xA1\0\0\0\0") && (HOLDS("\x8D\x6C\x24\x10") || HOLDS("\x8D\x6C\x24\x0C"))) {
            if (seh_prolog_count == sizeof seh_prologs / sizeof *seh_prologs)
                fail("Too many functions look like the start of an exception handler.");
            seh_prologs[seh_prolog_count++] = start;
        } else if (!seh_epilog && size <= 64 && HOLDS("\x64\x89\x0D\0\0\0\0") && HOLDS("\xC9\x51\xC3")) {
            seh_epilog = start;
        }
        if (!setjmp_function && HOLDS("\xC7\x42\x20\x30\x32\x43\x56"))
            setjmp_function = start;
        if (!longjmp_function && HOLDS("\x3D\x30\x32\x43\x56"))
            longjmp_function = start;
    }
}

int lift_main(int argc, char **argv)
{
    const char *path = NULL, *analysis = NULL, *functions_path = NULL, *identified = NULL, *abi = NULL;
    size_t per_file = 250;

    for (int i = 0; i < argc; i++) {
        const struct {
            const char *name, **value;
        } options[] = {
            { "--analysis-json", &analysis }, { "--functions", &functions_path }, { "--identified", &identified },
            { "--abi", &abi }, { "--gen-dir", &code_folder }, { "--game-name", &game_name },
        };
        size_t option = 0;

        if (argv[i][0] != '-') {
            path = argv[i];
            continue;
        }
        if (i + 1 == argc)
            fail("%s needs a value.", argv[i]);
        while (option < sizeof options / sizeof *options && strcmp(options[option].name, argv[i]))
            option++;
        if (option < sizeof options / sizeof *options)
            *options[option].value = argv[++i];
        else if (!strcmp(argv[i], "--split"))
            per_file = strtoul(argv[++i], NULL, 10);
        else
            fail("%s is not known.", argv[i]);
    }
    if (!path || !analysis || !functions_path || !code_folder || !game_name || !per_file)
        fail("recomp lift XBE --analysis-json FILE --functions FILE [--identified FILE] [--abi FILE] --gen-dir FOLDER"
             " --game-name NAME [--split COUNT]");

    image_load(path, analysis);
    code_start();
    routine_at = must(calloc(image.size, sizeof *routine_at));
    here = must(calloc(image.size, 1));
    place = must(calloc(image.size, sizeof *place));
    block_at = must(calloc(image.size, sizeof *block_at));
    crossing = must(calloc(image.size, 1));
    read_routines(functions_path);
    read_details(identified, abi);
    find_helpers();
    printf("%zu functions\n", routine_count);
    follow_calls();
    write_code(per_file);
    if (stubs.keys.count > 1)
        list_sort(&stubs.keys);
    write_header();
    write_stubs();
    write_dispatch();
    printf("%zu instructions without a translation, %zu call targets that are no function\n", not_lifted.keys.count,
           stubs.keys.count);
    return 0;
}
