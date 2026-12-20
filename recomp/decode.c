#include "recomp.h"

#include <stdlib.h>
#include <string.h>

#include <capstone/capstone.h>

enum { LONGEST = 15, BLOCK = 4096 };

static csh capstone;
static cs_insn *raw;

/* Every instruction that was decoded, in blocks so that pointers stay good. */
static Insn **blocks;
static uint32_t decoded_count;
static uint32_t *known;         /* by address: 0 not tried, 1 none, else its number + 2 */
static char *names;
static size_t names_used, names_room;

uint16_t *marks;
List listing;
size_t instruction_count;
static uint32_t *place;         /* by address: where it is in the listing, + 1 */

/* Jumps through a table and loads from a byte table, in the order they were found. */
typedef struct {
    uint32_t table, start, end;
} Site;
static Site *jumps, *loads;
static size_t jump_count, load_count;
static List table_refs;
Map table_ends;
static Map table_bases;         /* what a jump names, where its table really starts */

void decode_start(void)
{
    if (cs_open(CS_ARCH_X86, CS_MODE_32, &capstone) != CS_ERR_OK)
        fail("Capstone does not start.");
    cs_option(capstone, CS_OPT_DETAIL, CS_OPT_ON);
    raw = must(cs_malloc(capstone));
    known = must(calloc(image.size, sizeof *known));
    place = must(calloc(image.size, sizeof *place));
    marks = must(calloc(image.size, sizeof *marks));
}

static bool starts(const char *text, const char *with)
{
    return !strncmp(text, with, strlen(with));
}

static bool is_any(const char *name, const char *const *list)
{
    while (*list && strcmp(*list, name))
        list++;
    return *list != NULL;
}

static unsigned register_bit(int reg)
{
    static const int numbers[16] = {
        X86_REG_EAX, X86_REG_ECX, X86_REG_EDX, X86_REG_EBX, X86_REG_ESP, X86_REG_EBP, X86_REG_ESI, X86_REG_EDI,
        X86_REG_AX, X86_REG_CX, X86_REG_DX, X86_REG_BX, X86_REG_SP, X86_REG_BP, X86_REG_SI, X86_REG_DI
    };

    for (int i = 0; i < 16; i++)
        if (numbers[i] == reg)
            return 1u << i;
    return 0;
}

static uint8_t saved_register(const char *operands)
{
    return (uint8_t)(!strcmp(operands, "ebx") ? EBX : !strcmp(operands, "ebp") ? EBP
                     : !strcmp(operands, "esi") ? ESI : !strcmp(operands, "edi") ? EDI : 0);
}

static void find_kind(const char *name, const char *operands, Insn *insn)
{
    static const char *const branches[] = {
        "jo", "jno", "jb", "jnb", "jnae", "jae", "jc", "jnc", "jz", "je", "jnz", "jne", "jbe", "jna", "ja", "jnbe",
        "js", "jns", "jp", "jpe", "jnp", "jpo", "jl", "jnge", "jge", "jnl", "jle", "jng", "jg", "jnle", "jcxz",
        "jecxz", "loop", "loope", "loopz", "loopne", "loopnz", NULL
    };
    static const char *const ends[] = { "int3", "int", "ud2", "hlt", "iret", "iretd", NULL };
    static const char *const foreign[] = {
        "ud2", "ud0", "ud1", "retf", "in", "out", "insb", "insw", "insd", "outsb", "outsw", "outsd", NULL
    };
    const char *last = strrchr(name, ' ');
    uint32_t flags = 0;

    switch (*name) {
    case 'a': flags = !strcmp(name, "add") && starts(operands, "esp,") ? ADD_ESP : 0; break;
    case 'c': flags = !strcmp(name, "call") ? CALL : !strcmp(name, "cmp") ? COMPARE : 0; break;
    case 'e': flags = !strcmp(name, "enter") ? ENTER : 0; break;
    case 'i': flags = !strcmp(name, "int3") ? INT3 : 0; break;
    case 'j':
        flags = !strcmp(name, "jmp") ? JUMP : is_any(name, branches) ? BRANCH : 0;
        flags |= !strcmp(name, "ja") ? ABOVE : !strcmp(name, "jae") ? NOT_BELOW : 0;
        break;
    case 'l':
        flags = is_any(name, branches) ? BRANCH : !strcmp(name, "leave") ? LEAVE
              : !strcmp(name, "lea") && starts(operands, "ebp,") ? LEA_EBP : 0;
        break;
    case 'm':
        if (!strcmp(name, "mov"))
            flags = !strcmp(operands, "ebp, esp") ? MOV_EBP_ESP : !strcmp(operands, "edi, edi") ? MOV_EDI_EDI
                  : starts(operands, "eax, 0x") ? MOV_EAX_NUMBER : 0;
        break;
    case 'n': flags = !strcmp(name, "nop") ? NOP : 0; break;
    case 'p':
        if (!strcmp(name, "push")) {
            flags = PUSH | (starts(operands, "0x") ? PUSH_NUMBER : 0);
            insn->pushed = saved_register(operands);
        } else if (!strcmp(name, "pop")) {
            insn->popped = saved_register(operands);
        }
        break;
    case 'r': flags = !strcmp(name, "ret") || !strcmp(name, "retn") || !strcmp(name, "retf") ? RETURN : 0; break;
    case 's': flags = !strcmp(name, "sub") && starts(operands, "esp,") ? SUB_ESP : 0; break;
    }
    if (is_any(name, ends))
        flags |= STOPS;
    if (is_any(last ? last + 1 : name, foreign))
        flags |= NOT_GAME_CODE;
    insn->flags = flags;
}

/* Which of AF, CF, OF, PF, SF and ZF an instruction reads and sets. Where Capstone does not
 * say, it counts as all. */
static void find_flags(const cs_detail *detail, Insn *insn)
{
#define ONE(kind, flag) X86_EFLAGS_##kind##_##flag
#define SETS(flag) (ONE(MODIFY, flag) | ONE(SET, flag) | ONE(RESET, flag) | ONE(UNDEFINED, flag))
    static const uint64_t tests[6] = { ONE(TEST, AF), ONE(TEST, CF), ONE(TEST, OF),
                                       ONE(TEST, PF), ONE(TEST, SF), ONE(TEST, ZF) };
    static const uint64_t sets[6] = { SETS(AF), SETS(CF), SETS(OF), SETS(PF), SETS(SF), SETS(ZF) };
    const uint64_t eflags = detail->x86.eflags;

    for (int i = 0; i < detail->regs_read_count; i++)
        if (detail->regs_read[i] == X86_REG_EFLAGS)
            for (int flag = 0; flag < 6; flag++)
                insn->flags_read |= (uint8_t)((!eflags || eflags & tests[flag]) << flag);
    for (int i = 0; i < detail->regs_write_count; i++)
        if (detail->regs_write[i] == X86_REG_EFLAGS)
            for (int flag = 0; flag < 6; flag++)
                insn->flags_written |= (uint8_t)((!eflags || eflags & sets[flag]) << flag);
#undef ONE
#undef SETS
}

static void find_operands(const cs_x86 *x86, const char *name, Insn *insn)
{
    const cs_x86_op *first = &x86->operands[0], *second = &x86->operands[1];
    const bool pair = x86->op_count == 2, moves = !strcmp(name, "mov");

    if (!x86->op_count)
        return;
    if (first->type == X86_OP_IMM) {
        insn->operand = OPERAND_NUMBER;
    } else if (first->type == X86_OP_MEM) {
        insn->operand = OPERAND_MEMORY;
        insn->base = (uint8_t)first->mem.base;
        insn->index = (uint8_t)first->mem.index;
        insn->scale = (uint8_t)first->mem.scale;
        insn->segment = (uint8_t)first->mem.segment;
        insn->displacement = (uint32_t)first->mem.disp;
    } else {
        insn->operand = OPERAND_REGISTER;
        insn->reg = (uint8_t)first->reg;
    }

    if (insn->flags & (CALL | JUMP | BRANCH)) {
        if (first->type == X86_OP_IMM) {
            insn->flags |= HAS_TARGET;
            insn->target = (uint32_t)first->imm;
        } else if (first->type == X86_OP_MEM && !insn->base && !insn->index) {
            insn->flags |= HAS_MEMORY;
            insn->memory = insn->displacement;
        } else if (first->type == X86_OP_MEM && insn->index && !(insn->flags & CALL)
                   && in_image(insn->displacement)) {
            insn->flags |= HAS_TABLE;
            insn->table = insn->displacement;
        }
        return;
    }
    if (pair && (!strcmp(name, "movzx") || !strcmp(name, "movsx")) && second->type == X86_OP_MEM
        && second->size == 1 && (second->mem.index || second->mem.base) && in_image((uint32_t)second->mem.disp)) {
        insn->flags |= BYTE_LOAD;
        insn->displacement = (uint32_t)second->mem.disp;
    }
    for (int i = 0; i < x86->op_count; i++) {
        const cs_x86_op *operand = &x86->operands[i];

        if (operand->type == X86_OP_MEM && !(insn->flags & HAS_MEMORY) && !operand->mem.base && !operand->mem.index
            && in_image((uint32_t)operand->mem.disp)) {
            insn->flags |= HAS_MEMORY;
            insn->memory = (uint32_t)operand->mem.disp;
        }
        if (operand->type == X86_OP_IMM && !(insn->flags & HAS_IMMEDIATE) && in_image((uint32_t)operand->imm)) {
            insn->flags |= HAS_IMMEDIATE;
            insn->immediate = (uint32_t)operand->imm;
        }
    }
    if (!pair || first->type != X86_OP_REG)
        return;
    if (moves && second->type == X86_OP_IMM)
        insn->flags |= MOV_CONSTANT;
    if (moves && second->type == X86_OP_MEM && second->mem.base && !second->mem.index && !second->mem.disp)
        insn->flags |= LOADS_VTABLE;
    if (first->reg == X86_REG_ECX
        && (moves ? second->type == X86_OP_MEM && !second->mem.index && second->mem.disp
                    && (second->mem.base == X86_REG_ECX || !second->mem.base)
                  : (!strcmp(name, "add") || !strcmp(name, "sub")) && second->type == X86_OP_IMM))
        insn->flags |= ADJUSTS_THIS;
}

static bool decode_bytes(const uint8_t *bytes, size_t size, uint32_t address, Insn *insn)
{
    uint64_t next = address;
    cs_regs read, written;
    uint8_t read_count, written_count;

    if (!size || !cs_disasm_iter(capstone, &bytes, &size, &next, raw))
        return false;
    memset(insn, 0, sizeof *insn);
    insn->address = address;
    insn->size = (uint8_t)raw->size;
    find_kind(raw->mnemonic, raw->op_str, insn);
    find_operands(&raw->detail->x86, raw->mnemonic, insn);
    find_flags(raw->detail, insn);
    for (int i = 0; i < raw->detail->groups_count; i++) {
        const int group = raw->detail->groups[i];

        if (group == CS_GRP_INT || group == CS_GRP_IRET || group == CS_GRP_PRIVILEGE)
            insn->flags |= NOT_GAME_CODE;
    }
    if (cs_regs_access(capstone, raw, read, &read_count, written, &written_count) == CS_ERR_OK)
        for (int i = 0; i < written_count; i++)
            insn->written |= (uint16_t)register_bit(written[i]);
    return true;
}

const Insn *decode(uint32_t address)
{
    const Section *section;
    uint32_t *number;
    Insn insn;

    if (!in_image(address))
        return NULL;
    number = &known[address - image.base];
    if (!*number) {
        section = section_at(address);
        if (!section || address - section->address >= section->length
            || !decode_bytes(section->data + (address - section->address),
                             section->length - (address - section->address), address, &insn)) {
            *number = 1;
        } else {
            const size_t name = strlen(raw->mnemonic) + 1, operands = strlen(raw->op_str) + 1;

            if (names_used + name + operands > names_room)
                names = must(realloc(names, names_room = names_room ? 2 * names_room : 1 << 20));
            insn.text = (uint32_t)names_used;
            memcpy(names + names_used, raw->mnemonic, name);
            memcpy(names + names_used + name, raw->op_str, operands);
            names_used += name + operands;
            if (decoded_count % BLOCK == 0) {
                blocks = must(realloc(blocks, (decoded_count / BLOCK + 1) * sizeof *blocks));
                blocks[decoded_count / BLOCK] = must(malloc(BLOCK * sizeof **blocks));
            }
            blocks[decoded_count / BLOCK][decoded_count % BLOCK] = insn;
            *number = decoded_count++ + 2;
        }
    }
    return *number > 1 ? &blocks[(*number - 2) / BLOCK][(*number - 2) % BLOCK] : NULL;
}

const char *insn_name(const Insn *insn)
{
    return names + insn->text;
}

const char *insn_operands(const Insn *insn)
{
    return insn_name(insn) + strlen(insn_name(insn)) + 1;
}

void unmark_all(unsigned mask)
{
    for (uint32_t i = 0; i < image.size; i++)
        marks[i] &= (uint16_t)~mask;
}

/* The listing ------------------------------------------------------------- */

const Insn *instruction(uint32_t address)
{
    return in_image(address) && place[address - image.base] ? decode(address) : NULL;
}

const Insn *instruction_over(uint32_t address)
{
    for (uint32_t back = 1; back <= LONGEST; back++) {
        const Insn *insn = instruction(address - back);

        if (insn && insn->size > back)
            return insn;
    }
    return NULL;
}

int instructions_between(uint32_t start, uint32_t end)
{
    int count = 0;

    for (uint32_t address = start; address < end && in_image(address); address++)
        count += place[address - image.base] != 0;
    return count;
}

static void add_site(Site **sites, size_t *count, uint32_t table, const Insn *insn)
{
    if (!(*count & (*count - 1)))
        *sites = must(realloc(*sites, (*count ? 2 * *count : 1) * sizeof **sites));
    (*sites)[(*count)++] = (Site){ table, insn->address, insn->address + insn->size };
}

static void list_instruction(const Insn *insn)
{
    list_add(&listing, insn->address);
    place[insn->address - image.base] = (uint32_t)listing.count;
    instruction_count++;
    if (insn->flags & HAS_TABLE) {
        if (!marked(insn->table, TABLE_REF))
            list_add(&table_refs, insn->table);
        mark(insn->table, TABLE_REF);
        add_site(&jumps, &jump_count, insn->table, insn);
    }
    if (insn->flags & BYTE_LOAD) {
        mark(insn->displacement, BYTE_TABLE);
        add_site(&loads, &load_count, insn->displacement, insn);
    }
}

static void unlist_instruction(uint32_t address)
{
    uint32_t *at = &place[address - image.base];

    listing.at[*at - 1] = REMOVED;
    *at = 0;
    instruction_count--;
}

size_t sweep(const Section *section)
{
    const uint32_t end = section->address + section->file_size;
    const size_t before = listing.count;

    for (uint32_t address = section->address; address < end;) {
        const Insn *insn = decode(address);

        if (insn)
            list_instruction(insn);
        address += insn ? insn->size : 1;
    }
    return listing.count - before;
}

int decode_from(uint32_t address, bool replace)
{
    enum { MOST = 4096 };
    const Section *section = section_at(address);
    static List old;
    int added = 0;

    if (!section || !section->executable)
        return 0;
    old.count = 0;
    for (uint32_t at = address; at < section->address + section->file_size;) {
        const Insn *insn = decode(at);

        if (!insn || (at != address && instruction(at)))
            break;
        if (replace)
            for (uint32_t other = at - LONGEST; other < at + insn->size; other++) {
                const Insn *over = other == at ? NULL : instruction(other);

                if (over && other + over->size > at)
                    list_add(&old, other);
            }
        if (!instruction(at)) {
            list_instruction(insn);
            added++;
        }
        if (insn->flags & (RETURN | JUMP) || added >= MOST)
            break;
        at += insn->size;
    }
    for (size_t i = 0; i < old.count; i++)
        if (instruction(old.at[i]))
            unlist_instruction(old.at[i]);
    return added;
}

/* Jump tables ------------------------------------------------------------- */

int table_entries(uint32_t table, uint32_t *first)
{
    uint32_t end;

    map_get(&table_bases, table, &table);
    if (!map_get(&table_ends, table, &end))
        return 0;
    *first = table;
    return (int)(end - table) / 4;
}

static bool is_table_base(uint32_t table)
{
    for (size_t i = 0; i < table_bases.values.count; i++)
        if (table_bases.values.at[i] == table)
            return true;
    return false;
}

static bool jump_overlaps(uint32_t table, uint32_t slot)
{
    for (size_t i = 0; i < jump_count; i++)
        if (jumps[i].table == table && jumps[i].start < slot + 4 && slot < jumps[i].end)
            return true;
    return false;
}

static bool is_within(const Section *section, uint32_t address)
{
    return address - section->address < section->size;
}

static uint32_t apart(uint32_t a, uint32_t b)
{
    return a > b ? a - b : b - a;
}

/* The compiler puts the table of a switch behind its jump, in the middle of the function.
 * The sweep read it as code and came out of step: it is measured and stepped over here. */
int skip_jump_tables(void)
{
    enum { FEWEST = 3, MOST = 512, NEAR_BY = 0x400 };
    List tables = { 0 };
    int found = 0;

    for (size_t i = 0; i < table_refs.count; i++)
        list_add(&tables, table_refs.at[i]);
    list_sort(&tables);
    for (size_t i = 0; i < tables.count; i++) {
        uint32_t table = tables.at[i], target, named = 0;
        const Section *home = section_at(table);
        uint32_t entries = 0, back = 0;
        bool have_named;

        if (!home)
            continue;
        while (entries < MOST && !marked(table + 4 * entries, BYTE_TABLE)
               && word_at(table + 4 * entries, &target) && is_within(home, target))
            entries++;
        /* A copying function's jump names the word before its table: its index starts at 1. */
        if (!entries && word_at(table + 4, &named) && is_within(home, named)) {
            while (entries < MOST && !marked(table + 4 + 4 * entries, BYTE_TABLE)
                   && word_at(table + 4 + 4 * entries, &target) && is_within(home, target)
                   && apart(target, named) <= NEAR_BY)
                entries++;
            if (entries >= FEWEST) {
                map_set(&table_bases, table, table + 4);
                table += 4;
            } else {
                entries = 0;
            }
        }
        /* Or it names the last word, and the index counts down. */
        have_named = entries && !is_table_base(table) && word_at(table, &named);
        while (have_named && entries + back < MOST) {
            const uint32_t slot = table - 4 * (back + 1);

            if (jump_overlaps(table, slot) || !word_at(slot, &target) || !is_within(home, target)
                || apart(target, named) > NEAR_BY)
                break;
            back++;
        }
        if (back) {
            map_set(&table_bases, table, table - 4 * back);
            table -= 4 * back;
            entries += back;
        }
        if (entries < FEWEST)
            continue;
        for (uint32_t address = table - 16; address < table + 4 * entries; address++) {
            const Insn *insn = instruction(address);

            if (insn && address + insn->size > table)
                unlist_instruction(address);
        }
        map_set(&table_ends, table, table + 4 * entries);
        mark(table, TABLE_START);
        decode_from(table + 4 * entries, false);
        found++;
    }
    free(tables.at);
    return found;
}

static const Insn *instruction_before(uint32_t address)
{
    for (uint32_t back = 1; back <= LONGEST; back++) {
        const Insn *insn = instruction(address - back);

        if (insn && insn->size == back)
            return insn;
    }
    return NULL;
}

int64_t index_table_length(uint32_t table)
{
    for (size_t i = 0; i < load_count; i++) {
        const Insn *branch, *compare;
        const char *number;
        char *end;
        long long bound;

        if (loads[i].table != table || !(branch = instruction_before(loads[i].start))
            || !(branch->flags & (ABOVE | NOT_BELOW)) || !(compare = instruction_before(branch->address))
            || !(compare->flags & COMPARE) || !(number = strchr(insn_operands(compare), ',')))
            continue;
        number += strspn(number, ", ");
        bound = strtoll(number, &end, 0);
        if (end == number || *end || bound < 0)
            continue;
        return branch->flags & ABOVE ? bound + 1 : bound;
    }
    return -1;
}

/* Following control flow -------------------------------------------------- */

static bool is_inside(uint32_t address, uint32_t low, uint32_t high)
{
    const Section *section;

    if (high)
        return address >= low && address < high;
    section = section_at(address);
    return section && section->code;
}

void reach(const uint32_t *entries, size_t count, uint32_t low, uint32_t high, List *out)
{
    static uint32_t *visited, turn;
    static List work;

    if (!visited)
        visited = must(calloc(image.size, sizeof *visited));
    turn++;
    out->count = work.count = 0;
    for (size_t i = 0; i < count; i++)
        list_add(&work, entries[i]);
    while (work.count) {
        uint32_t address = work.at[--work.count];

        for (;;) {
            const Insn *insn;

            if (!in_image(address) || visited[address - image.base] == turn || !is_inside(address, low, high)
                || !(insn = instruction(address)))
                break;
            visited[address - image.base] = turn;
            list_add(out, address);
            if (insn->flags & HAS_TARGET && is_inside(insn->target, low, high))
                list_add(&work, insn->target);
            if (insn->flags & (JUMP | RETURN))
                break;
            address += insn->size;
        }
    }
}

/* Looking at code without listing it -------------------------------------- */

/* Like decode(), in a window of the file that may run over the end of its section. */
static const Insn *decode_in_file(const uint8_t *window, uint32_t start, uint32_t address, uint32_t end, Insn *spare)
{
    const Section *section = section_at(start);
    const Insn *insn = NULL;

    if (section && address >= section->address && address - section->address + LONGEST <= section->file_size)
        insn = decode(address);
    else if (address < end && decode_bytes(window + (address - start), end - address, address, spare))
        insn = spare;
    return insn && address + insn->size <= end ? insn : NULL;
}

typedef enum { ENDS_OTHERWISE, ENDS_IN_RETURN, ENDS_IN_TAIL } Ending;

static Ending straight_line(uint32_t address, int most, uint32_t *tail)
{
    const Section *section = section_at(address);
    bool padding = false, more = true;
    int count = 0;

    if (!section || !section->executable)
        return ENDS_OTHERWISE;
    while (more && count < most) {
        const uint32_t start = address, end = start + 8 * (uint32_t)(most - count);
        const uint8_t *window = bytes_at(start, end - start);
        const Insn *insn;
        Insn spare;

        if (!window)
            return ENDS_OTHERWISE;
        more = false;
        for (; (insn = decode_in_file(window, start, address, end, &spare)); address += insn->size) {
            count++;
            padding |= (insn->flags & INT3) != 0;
            if (insn->flags & RETURN)
                return ENDS_IN_RETURN;
            if (insn->flags & JUMP) {
                if (insn->operand == OPERAND_MEMORY && insn->index) {
                    /* A switch: it goes on in the first case behind the jump. */
                    uint32_t first = 0, target, arm = 0xFFFFFFFFu;
                    const int entries = table_entries(insn->displacement, &first);

                    for (int i = 0; i < entries; i++)
                        if (word_at(first + 4 * (uint32_t)i, &target) && target > insn->address && target < arm)
                            arm = target;
                    if (arm == 0xFFFFFFFFu)
                        return ENDS_OTHERWISE;
                    address = arm;
                    more = true;
                    break;
                }
                if (!(insn->flags & HAS_TARGET))
                    return ENDS_OTHERWISE;
                if (insn->target <= insn->address || insn->target >= end) {
                    if (padding)
                        return ENDS_OTHERWISE;
                    *tail = insn->target;
                    return ENDS_IN_TAIL;
                }
            }
            if (count >= most)
                return ENDS_OTHERWISE;
        }
    }
    return ENDS_OTHERWISE;
}

bool is_returning_body(uint32_t address, int most)
{
    uint32_t tail;

    return straight_line(address, most, &tail) == ENDS_IN_RETURN;
}

bool tail_call_of(uint32_t address, uint32_t *target)
{
    return straight_line(address, 64, target) == ENDS_IN_TAIL;
}

bool block_tail_jump(uint32_t address, uint32_t most, uint32_t *target)
{
    const Section *section = section_at(address);
    const Insn *insn;
    uint64_t end;

    if (!section || !section->executable)
        return false;
    end = (uint64_t)address + 8 * (uint64_t)most;
    if (end > section->address + section->length)
        end = section->address + section->length;
    for (uint32_t count = 0; count < most && address < end && (insn = decode(address))
                             && address + insn->size <= end; count++, address += insn->size) {
        if (insn->flags & RETURN)
            return false;
        if (insn->flags & JUMP) {
            *target = insn->target;
            return (insn->flags & HAS_TARGET) != 0;
        }
    }
    return false;
}

/* Up to `most` instructions in the `size` bytes from here on. */
static int first_few(uint32_t address, uint32_t size, const Insn **found, int most)
{
    const Section *section = section_at(address);
    const uint32_t end = address + size;
    int count = 0;

    if (!section || !section->executable)
        return 0;
    while (count < most && (found[count] = decode(address)) && address + found[count]->size <= end)
        address += found[count++]->size;
    return count;
}

/* mov eax, [ecx]; jmp [eax + N]: calls a virtual function, perhaps of a part of the object. */
bool is_vcall_thunk(uint32_t address)
{
    const Section *section = section_at(address);
    const uint8_t *window = section && section->executable ? bytes_at(address, 16) : NULL;
    Insn insns[3], spare, *first = insns;
    int count = 0;

    if (!window)
        return false;
    for (uint32_t at = address; count < 3; at += insns[count++].size) {
        const Insn *insn = decode_in_file(window, address, at, address + 16, &spare);

        if (!insn)
            break;
        insns[count] = *insn;
    }
    if (count == 3 && first->flags & ADJUSTS_THIS) {
        first++;
        count--;
    }
    return count >= 2 && first[0].flags & LOADS_VTABLE && first[1].flags & JUMP
           && first[1].operand == OPERAND_MEMORY && first[1].base == first[0].reg && !first[1].index;
}

bool is_prologue(uint32_t address)
{
    const Insn *found[3];
    const int count = first_few(address, 16, found, 2);

    if (!count)
        return false;
    if (found[0]->flags & PUSH && found[0]->pushed == EBP)
        return count > 1 && found[1]->flags & (MOV_EBP_ESP | LEA_EBP);
    if ((found[0]->flags & PUSH && found[0]->pushed) || found[0]->flags & (SUB_ESP | MOV_EDI_EDI))
        return true;
    /* Helpers that set up the frame: for exceptions, and for one larger than a page. */
    if (found[0]->flags & PUSH_NUMBER && count > 1 && found[1]->flags & PUSH_NUMBER)
        return first_few(address, 24, found, 3) > 2 && found[2]->flags & CALL;
    return found[0]->flags & MOV_EAX_NUMBER && count > 1 && found[1]->flags & CALL;
}

bool is_constant_stub(uint32_t address)
{
    const Insn *found[2];

    return first_few(address, 12, found, 2) == 2 && found[0]->flags & MOV_CONSTANT && found[1]->flags & RETURN;
}

bool is_function_body(uint32_t address)
{
    const Section *section = section_at(address);

    if (!section || !section->executable)
        return false;
    for (int count = 0; count < 8192; count++) {
        const Insn *insn = decode(address);

        if (!insn)
            return false;
        if (insn->flags & (RETURN | JUMP))
            return true;
        address += insn->size;
        if (address - section->address >= section->size)
            return false;
    }
    return false;
}

/* Closed bodies ----------------------------------------------------------- */

enum { SEEN = 1, ENTERED = 2, AFTER_CALL = 4, JUMPED_TO = 8, SEEN_BITS = 4 };
enum { STAYS, LEAVES, SWITCHES };
typedef struct {
    const Insn *insn;
    int role;
} Step;

static uint32_t *seen, seen_turn;
static Step *body;
static size_t body_count, body_room;
static List entries_left;

static uint32_t *seen_at(uint32_t address)
{
    uint32_t *bits = &seen[address - image.base];

    if (*bits >> SEEN_BITS != seen_turn)
        *bits = seen_turn << SEEN_BITS;
    return bits;
}

static bool was_seen(uint32_t address, unsigned bits)
{
    return in_image(address) && *seen_at(address) & bits;
}

static void note(uint32_t address, unsigned bits)
{
    if (in_image(address))
        *seen_at(address) |= bits;
}

static int by_address(const void *a, const void *b)
{
    const uint32_t x = ((const Step *)a)->insn->address, y = ((const Step *)b)->insn->address;

    return (x > y) - (x < y);
}

/* A word that names the end of a function may start behind its comparison. */
static bool reads_flags_first(uint32_t address, uint32_t upper)
{
    unsigned pending = 0x3F;
    const Insn *insn;

    for (; pending && address < upper && (insn = decode(address)) && address + insn->size <= upper;
         address += insn->size) {
        if (insn->flags_read & pending)
            return true;
        pending &= ~(unsigned)insn->flags_written;
        if (insn->flags & (CALL | JUMP) || (insn->flags & RETURN && !(insn->flags & NOT_GAME_CODE)))
            break;
    }
    return false;
}

/* Adds all that can be reached from entries_left to the body. Which registers it writes. */
static unsigned follow(uint32_t lower, uint32_t upper)
{
    unsigned written = 0;

    while (entries_left.count) {
        uint32_t address = entries_left.at[--entries_left.count];
        const Insn *insn;

        for (; address >= lower && address < upper && !was_seen(address, SEEN) && (insn = decode(address))
               && address + insn->size <= upper; address += insn->size) {
            note(address, SEEN);
            if (body_count == body_room)
                body = must(realloc(body, (body_room = body_room ? 2 * body_room : 1024) * sizeof *body));
            body[body_count++] = (Step){ insn, STAYS };
            written |= insn->written;
            if (insn->flags & CALL)
                note(address + insn->size, AFTER_CALL);
            if (insn->flags & (JUMP | BRANCH) && insn->flags & HAS_TARGET) {
                note(insn->target, JUMPED_TO);
                list_add(&entries_left, insn->target);
            }
            if (insn->flags & (JUMP | RETURN | STOPS))
                break;
        }
    }
    return written;
}

/* A part of a function that restores what its beginning saved cannot be called. */
static bool builds_its_frame(bool backward)
{
    unsigned pushed = 0, popped = 0;
    uint32_t flags = 0;
    bool trap = false, writes_esp = false;

    for (size_t i = 0; i < body_count; i++) {
        const Insn *insn = body[i].insn;

        pushed |= insn->pushed;
        popped |= insn->popped;
        flags |= insn->flags;
        trap |= insn->flags & INT3 && was_seen(insn->address, AFTER_CALL);
        writes_esp |= (insn->written & ESP) != 0;
    }
    if (popped & ~pushed || (flags & LEAVE && !(pushed & EBP))
        || (flags & ADD_ESP && !(flags & (PUSH | ENTER | SUB_ESP))))
        return false;
    return backward || popped || flags & RETURN || trap || !writes_esp;
}

/* One way on from an instruction: allowed or not, and does it leave or go back? */
static bool check_edge(const Insn *insn, uint32_t edge, bool by_jump, uint32_t lower, uint32_t upper,
                       const Closing *how, bool *exits, bool *backward)
{
    const bool named = insn->flags & (JUMP | BRANCH) && insn->flags & HAS_TARGET && edge == insn->target;

    if (was_seen(edge, SEEN)) {
        *backward |= edge <= insn->address;
        return true;
    }
    if (!(by_jump || named))
        return false;
    if (!marked(edge, how->tails)) {
        if (!how->escapes || !named || (edge >= lower && edge < upper))
            return false;
        list_add(how->escapes, edge);
    }
    *exits = true;
    return true;
}

bool is_closed_body(uint32_t address, uint32_t lower, uint32_t upper, const Closing *how)
{
    const Section *section = section_at(address);
    bool more = true, exits = false, backward = false;
    unsigned written = 0;
    uint32_t end;

    if (!section || !section->executable)
        return false;
    if (lower < section->address)
        lower = section->address;
    if (upper > section->address + section->length)
        upper = section->address + section->length;
    if (how->entry_frame && reads_flags_first(address, upper))
        return false;
    if (!seen)
        seen = must(calloc(image.size, sizeof *seen));
    seen_turn++;
    body_count = entries_left.count = 0;
    list_add(&entries_left, address);
    note(address, ENTERED);

    /* The cases of a switch are entries too, and can bring more of them. */
    while (more) {
        written |= follow(lower, upper);
        more = false;
        for (size_t i = 0; i < body_count; i++) {
            const Insn *insn = body[i].insn;
            uint32_t first = 0, target;
            int count;

            if (!(insn->flags & JUMP) || insn->flags & HAS_TARGET)
                continue;
            if (insn->operand == OPERAND_NONE)
                return false;
            count = insn->operand == OPERAND_MEMORY && insn->index ? table_entries(insn->displacement, &first) : 0;
            if (how->indirect != INDIRECT_NEVER && !count) {
                /* A jump to a register only if the body itself put something there. */
                if (how->indirect == INDIRECT_MEMORY && insn->operand != OPERAND_MEMORY
                    && !(written & register_bit(insn->reg)))
                    return false;
                body[i].role = LEAVES;
                continue;
            }
            if (!count || insn->base || insn->scale != 4 || insn->segment)
                return false;
            for (int j = 0; j < count; j++) {
                if (!word_at(first + 4 * (uint32_t)j, &target))
                    target = 0;
                if (target < lower || target >= upper) {
                    if (!marked(target, how->tails))
                        return false;
                    continue;
                }
                if (!was_seen(target, ENTERED)) {
                    list_add(&entries_left, target);
                    more = true;
                }
                note(target, ENTERED | JUMPED_TO);
            }
            body[i].role = SWITCHES;
        }
    }
    if (body_count > 1)
        qsort(body, body_count, sizeof *body, by_address);

    end = lower;
    for (size_t i = 0; i < body_count; i++) {
        const Insn *insn = body[i].insn;

        if (insn->address < end || insn->address + insn->size > upper)
            return false;
        end = insn->address + insn->size;
        /* The compiler puts a trap behind a call that never returns. */
        if (insn->flags & INT3 && was_seen(insn->address, AFTER_CALL) && !was_seen(insn->address, JUMPED_TO)) {
            exits = true;
            continue;
        }
        if (insn->flags & NOT_GAME_CODE)
            return false;
        if (insn->flags & RETURN || body[i].role == LEAVES) {
            exits = true;
            continue;
        }
        if (body[i].role == SWITCHES) {
            uint32_t first = 0, edge;
            const int count = table_entries(insn->displacement, &first);

            for (int j = 0; j < count; j++)
                if (!check_edge(insn, word_at(first + 4 * (uint32_t)j, &edge) ? edge : 0, true, lower, upper, how,
                                &exits, &backward))
                    return false;
        } else if (insn->flags & (JUMP | BRANCH)
                   && (!(insn->flags & HAS_TARGET)
                       || !check_edge(insn, insn->target, true, lower, upper, how, &exits, &backward))) {
            return false;
        }
        if (!(insn->flags & JUMP) && !check_edge(insn, end, false, lower, upper, how, &exits, &backward))
            return false;
    }
    if (how->entry_frame && !builds_its_frame(backward))
        return false;
    return body_count && (exits || backward);
}
