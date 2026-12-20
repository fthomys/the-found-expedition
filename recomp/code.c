#include "lift.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include <capstone/capstone.h>

/* Text -------------------------------------------------------------------- */

typedef struct Page {
    struct Page *next;
    size_t size;
    char data[];
} Page;
static Page *first_page, *page;
static size_t page_used;

const char *text(const char *format, ...)
{
    enum { PAGE = 1 << 20 };
    va_list arguments;
    char *start;
    int length;

    for (;;) {
        const size_t room = page ? page->size - page_used : 0;

        start = page ? page->data + page_used : NULL;
        va_start(arguments, format);
        length = vsnprintf(start, room, format, arguments);
        va_end(arguments);
        if (length < 0)
            fail("A text cannot be written.");
        if ((size_t)length < room)
            break;
        if (page && page->next && page->next->size > (size_t)length) {
            page = page->next;
        } else {
            const size_t size = (size_t)length + 1 > PAGE ? (size_t)length + 1 : PAGE;
            Page *fresh = must(malloc(sizeof *fresh + size));

            fresh->size = size;
            fresh->next = page ? page->next : NULL;
            if (page)
                page->next = fresh;
            else
                first_page = fresh;
            page = fresh;
        }
        page_used = 0;
    }
    page_used += (size_t)length + 1;
    return start;
}

void text_clear(void)
{
    page = first_page;
    page_used = 0;
}

void put(Lines *lines, const char *line)
{
    if (lines->count == lines->room)
        lines->at = must(realloc((void *)lines->at,
                                 (lines->room = lines->room ? 2 * lines->room : 256) * sizeof *lines->at));
    lines->at[lines->count++] = line;
}

void put_at(Lines *lines, size_t place, const char *line)
{
    put(lines, line);
    memmove((void *)(lines->at + place + 1), (void *)(lines->at + place),
            (lines->count - 1 - place) * sizeof *lines->at);
    lines->at[place] = line;
}

/* Mnemonics --------------------------------------------------------------- */

bool is_one_of(const char *name, const char *list)
{
    const size_t length = strlen(name);

    for (const char *at = list; (at = strstr(at, name)); at += length)
        if ((at == list || at[-1] == ' ') && (at[length] == ' ' || !at[length]))
            return true;
    return false;
}

static const struct {
    uint32_t kind;
    const char *names;
} kinds[] = {
    { IS_CALL, "call" }, { IS_RETURN, "ret retn retf" }, { IS_JUMP, "jmp" },
    { IS_BRANCH, "jo jno jb jnb jae je jz jne jnz jbe ja jnae jna js jns jp jnp jl jge jle jg jcxz jecxz loop loope "
                 "loopne" },
    { SETS_FLAGS, "cmp test sub add and or xor inc dec neg shl shr sar imul mul adc sbb comiss comisd ucomiss "
                  "ucomisd" },
    { KEEPS_RESULT, "and or xor adc sbb neg shl sal shr sar shld shrd add sub xadd" },
    { TRACKS_CARRY, "add sub adc sbb shl shr sar" },
    { CHANGES_BIT, "bts btr btc" },
    { ZERO_FROM_RESULT, "sub add and or xor inc dec neg adc sbb shl shr sar" },
    { SETS_EFLAGS, "shld shrd rol ror rcl rcr bsf bsr bt bts btr btc cmpxchg cmpxchg8b xadd" },
    { FLAGS_UNDEFINED, "div idiv rdtsc" },
    { COMPARES_STRINGS, "cmpsb cmpsw cmpsd scasb scasw scasd" },
    { COMPARES_FLOATS, "fcomi fcomip fcompi fucomi fucomip fucompi" },
    { COMPARES_SSE, "comiss comisd ucomiss ucomisd" },
    { NAMED_SSE_COMPARE, "cmpeqps cmpeqss cmpltps cmpltss cmpleps cmpless cmpunordps cmpunordss cmpneqps cmpneqss "
                         "cmpnltps cmpnltss cmpnleps cmpnless cmpordps cmpordss" },
    { WRITES_FLAGS, "add sub cmp test and or xor inc dec neg shl sal shr sar mul imul bsf bsr bt bts btr btc cmpxchg "
                    "cmpxchg8b xadd popf popfd sahf comiss ucomiss comisd ucomisd fcomi fcomip fucomi fucomip" },
    { ENDS_CODE, "int3 ud2 hlt iret iretd" }, { IS_INTERRUPT_RETURN, "iret iretd" },
    { SHIFTS, "shl sal shr sar shld shrd" }, { ROTATES, "rol ror rcl rcr" },
    { NEEDS_CARRY, "adc sbb stc clc cmc rcl rcr" },
    { FLAGS_STAY,
      "mov lea push pop nop leave ret movzx movsx xchg bswap cdq cwde cbw cwd lahf not call int3 int wait cld std cli "
      "sti loop loope loopne pushfd pushal pushad popal popad cpuid sgdt ljmp sfence wbinvd stmxcsr ldmxcsr movss "
      "movsd addss subss mulss divss minss maxss sqrtss rsqrtss rcpss addsd subsd mulsd divsd minsd maxsd sqrtsd "
      "cvtsi2ss cvtss2si cvttss2si cvtsi2sd cvtsd2si cvttsd2si cvtss2sd cvtsd2ss cvtps2dq cvttps2dq cmpss cmpsd "
      "cmpltss cmpeqss cmpleps cmpneqss movaps movups movlps movhps movlhps movhlps addps subps mulps divps minps "
      "maxps sqrtps rsqrtps rcpps shufps unpcklps unpckhps andps orps xorps andnps cmpps cmpneqps movmskps movapd "
      "movupd addpd subpd mulpd divpd movd movq movntq cvtps2pi cvttps2pi pinsrw pextrw emms paddb paddw paddd paddq "
      "psubb psubw psubd paddsb paddsw paddusb psubsb psubsw psubusb pavgb pavgw pminsw pmaxsw psadbw pminub pmaxub "
      "pmullw pmulhw pmulhuw pmaddwd maskmovq pand pandn por pxor pcmpeqb pcmpeqw pcmpeqd pcmpgtb pcmpgtw pcmpgtd "
      "psllw pslld psllq psrlw psrld psrlq psraw psrad pshufw pshufd pshufhw pshuflw punpcklbw punpcklwd punpckldq "
      "punpcklqdq punpckhbw punpckhwd punpckhdq punpckhqdq packsswb packssdw packuswb pmovmskb paddusw psubusw stosb "
      "stosw stosd movsb movsw movsd lodsb lodsw lodsd prefetchnta prefetcht0 prefetcht1 prefetcht2" },
};

static Condition find_condition(const char *text)
{
    static const struct {
        const char *text;
        Condition condition;
    } all[] = {
        { "e", CC_E }, { "ne", CC_NE }, { "b", CC_B }, { "ae", CC_AE }, { "be", CC_BE }, { "a", CC_A }, { "l", CC_L },
        { "ge", CC_GE }, { "le", CC_LE }, { "g", CC_G }, { "s", CC_S }, { "ns", CC_NS }, { "o", CC_O },
        { "no", CC_NO }, { "p", CC_P }, { "np", CC_NP }
    };

    for (size_t i = 0; i < sizeof all / sizeof *all; i++)
        if (!strcmp(all[i].text, text))
            return all[i].condition;
    return CC_NONE;
}

static uint32_t flags_asked(const char *name, uint32_t kind)
{
    const char *condition;

    if (is_one_of(name, "adc sbb rcl rcr cmc salc"))
        return READS_CARRY;
    if (is_one_of(name, "pushf pushfd lahf"))
        return READS_CARRY | READS_OTHER;
    if (is_one_of(name, "into loope loopne"))
        return READS_OTHER;
    if (kind & IS_BRANCH && !is_one_of(name, "loop jecxz jcxz"))
        condition = name + 1;
    else if (kind & (IS_SETCC | IS_CMOV | IS_FCMOV))
        condition = name + (kind & IS_SETCC ? 3 : kind & IS_CMOV ? 4 : 5);
    else
        return 0;
    if (is_one_of(condition, "b nae c ae nb nc"))
        return READS_CARRY;
    return is_one_of(condition, "be na a nbe") ? READS_CARRY | READS_OTHER : READS_OTHER;
}

const Name *name_of(const char *wanted)
{
    enum { ROOM = 4096 };
    static Name *names[ROOM];
    uint32_t hash = 2166136261u;
    Name *name;

    for (const char *at = wanted; *at; at++)
        hash = (hash ^ (uint8_t)*at) * 16777619u;
    for (hash %= ROOM; names[hash]; hash = (hash + 1) % ROOM)
        if (!strcmp(names[hash]->text, wanted))
            return names[hash];
    name = names[hash] = must(calloc(1, sizeof *name));
    name->text = strcpy(must(malloc(strlen(wanted) + 1)), wanted);
    for (size_t i = 0; i < sizeof kinds / sizeof *kinds; i++)
        if (is_one_of(wanted, kinds[i].names))
            name->kind |= kinds[i].kind;
    if (!strncmp(wanted, "set", 3)) {
        name->kind |= IS_SETCC;
        name->condition = find_condition(wanted + 3);
    } else if (!strncmp(wanted, "cmov", 4)) {
        name->kind |= IS_CMOV;
        name->condition = find_condition(wanted + 4);
    } else if (!strncmp(wanted, "fcmov", 5)) {
        name->kind |= IS_FCMOV;
    } else if (*wanted == 'j') {
        name->condition = find_condition(wanted + 1);
    } else if (!strncmp(wanted, "rep", 3)) {
        name->kind |= IS_REPEATED;
    }
    name->kind |= flags_asked(wanted, name->kind);
    return name;
}

/* Registers --------------------------------------------------------------- */

static csh capstone;
static cs_insn *raw;
static char registers[256][16];
static uint8_t widths[256];
int reg_eax = X86_REG_EAX, reg_esp = X86_REG_ESP, reg_ebp = X86_REG_EBP, reg_fs = X86_REG_FS;

const char *register_name(int reg)
{
    return registers[reg];
}

int register_width(int reg)
{
    return widths[reg];
}

bool is_register32(int reg)
{
    return widths[reg] == 4;
}

/* Instructions ------------------------------------------------------------ */

enum { BLOCK = 4096 };
static Code **blocks;
static uint32_t code_count, *known;
static Page *operand_page;
static size_t operand_used;

void code_start(void)
{
    static const int wide[] = { X86_REG_EAX, X86_REG_EBX, X86_REG_ECX, X86_REG_EDX, X86_REG_ESI, X86_REG_EDI,
                                X86_REG_EBP, X86_REG_ESP };

    if (cs_open(CS_ARCH_X86, CS_MODE_32, &capstone) != CS_ERR_OK)
        fail("Capstone does not start.");
    cs_option(capstone, CS_OPT_DETAIL, CS_OPT_ON);
    raw = must(cs_malloc(capstone));
    known = must(calloc(image.size, sizeof *known));
    for (int i = 0; i < 256; i++) {
        const char *name = cs_reg_name(capstone, (unsigned)i);

        snprintf(registers[i], sizeof registers[i], "%s", name ? name : "");
        if (name && is_one_of(name, "al ah bl bh cl ch dl dh"))
            widths[i] = 1;
        else if (name && is_one_of(name, "ax bx cx dx si di bp sp"))
            widths[i] = 2;
    }
    for (size_t i = 0; i < sizeof wide / sizeof *wide; i++)
        widths[wide[i]] = 4;
}

static const char *keep_operands(const char *operands)
{
    const size_t size = strlen(operands) + 1;
    char *place;

    if (!operand_page || operand_used + size > operand_page->size) {
        operand_page = must(malloc(sizeof *operand_page + (1 << 20)));
        operand_page->size = 1 << 20;
        operand_used = 0;
    }
    place = operand_page->data + operand_used;
    operand_used += size;
    return memcpy(place, operands, size);
}

static void read_operand(const cs_x86_op *from, Op *op)
{
    memset(op, 0, sizeof *op);
    if (from->type == X86_OP_IMM) {
        op->type = OP_NUMBER;
        op->value = (uint32_t)from->imm;
    } else if (from->type == X86_OP_MEM) {
        op->type = OP_MEMORY;
        op->base = (uint8_t)from->mem.base;
        op->index = (uint8_t)from->mem.index;
        op->scale = (uint8_t)from->mem.scale;
        op->size = from->size;
        op->segment = (uint8_t)from->mem.segment;
        op->negative = from->mem.disp < 0;
        op->value = (uint32_t)from->mem.disp;
    } else {
        op->type = OP_REGISTER;
        op->reg = (uint8_t)from->reg;
    }
}

const Code *code_at(uint32_t address, uint32_t end)
{
    const Section *section;
    const uint8_t *bytes;
    uint32_t *number;
    uint64_t next = address;
    size_t size;
    Code *code;

    if (!in_image(address))
        return NULL;
    number = &known[address - image.base];
    if (!*number) {
        section = section_at(address);
        *number = 1;
        if (section && address - section->address < section->length) {
            bytes = section->data + (address - section->address);
            size = section->length - (address - section->address);
            if (cs_disasm_iter(capstone, &bytes, &size, &next, raw)) {
                const cs_x86 *x86 = &raw->detail->x86;

                if (code_count % BLOCK == 0) {
                    blocks = must(realloc(blocks, (code_count / BLOCK + 1) * sizeof *blocks));
                    blocks[code_count / BLOCK] = must(calloc(BLOCK, sizeof **blocks));
                }
                if (x86->op_count > 4)
                    fail("%08X: more than four operands", address);
                code = &blocks[code_count / BLOCK][code_count % BLOCK];
                code->address = address;
                code->size = (uint8_t)raw->size;
                code->count = x86->op_count;
                code->name = name_of(raw->mnemonic);
                code->operands = keep_operands(raw->op_str);
                for (int i = 0; i < x86->op_count; i++) {
                    read_operand(&x86->operands[i], &code->ops[i]);
                    if (code->ops[i].type == OP_NUMBER && code->name->kind & (IS_CALL | IS_JUMP | IS_BRANCH)) {
                        code->has_target = true;
                        code->target = code->ops[i].value;
                    }
                }
                *number = code_count++ + 2;
            }
        }
    }
    if (*number == 1)
        return NULL;
    code = &blocks[(*number - 2) / BLOCK][(*number - 2) % BLOCK];
    return address + code->size <= end ? code : NULL;
}
