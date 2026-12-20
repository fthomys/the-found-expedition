/* One instruction after the other as C. The lines have to be those of the toolkit's
 * tools/recomp/lifter.py, whose comments tell why each is the way it is. */

#include "lift.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

Current current;
uint32_t seh_prologs[8], seh_epilog, setjmp_function, longjmp_function;
int seh_prolog_count;
Map not_lifted;

static void leave_to_toolkit(const Code *code)
{
    fail("%08X: %s %s is something only the toolkit translates.", code->address, code->name->text, code->operands);
}

bool is_seh_helper(uint32_t address)
{
    for (int i = 0; i < seh_prolog_count; i++)
        if (seh_prologs[i] == address)
            return true;
    return seh_epilog && address == seh_epilog;
}

static bool is(const Code *code, const char *name)
{
    return !strcmp(code->name->text, name);
}

static bool starts(const char *name, const char *with)
{
    return !strncmp(name, with, strlen(with));
}

static bool ends(const char *name, const char *with)
{
    const size_t length = strlen(name), end = strlen(with);

    return length >= end && !strcmp(name + length - end, with);
}

/* Operands ---------------------------------------------------------------- */

static const char *number(uint32_t value)
{
    return text(value <= 9 ? "%u" : value > 0x7FFFFFFF ? "0x%08Xu" : "0x%X", value);
}

static bool is_segment(int reg)
{
    return is_one_of(register_name(reg), "fs gs cs ds es ss");
}

static const char *read_register(int reg)
{
    const char *name = register_name(reg);

    if (is_segment(reg))
        return text("0 /* seg:%s */", name);
    if (register_width(reg) == 1)
        return text("%s(e%cx)", name[1] == 'h' ? "HI8" : "LO8", name[0]);
    if (register_width(reg) == 2)
        return text("LO16(e%s)", name);
    return name;
}

static const char *write_register(int reg, const char *value)
{
    const char *name = register_name(reg);

    if (is_segment(reg))
        return text("/* mov %s, %s - segment register */;", name, value);
    if (register_width(reg) == 1)
        return text("SET_%s(e%cx, %s);", name[1] == 'h' ? "HI8" : "LO8", name[0], value);
    if (register_width(reg) == 2)
        return text("SET_LO16(e%s, %s);", name, value);
    return text("%s = %s;", name, value);
}

static const char *address_of(const Op *op)
{
    char all[160];
    size_t used = 0;

#define PART(...) \
    (used += (size_t)snprintf(all + used, sizeof all - used, "%s", used ? " + " : ""), \
     used += (size_t)snprintf(all + used, sizeof all - used, __VA_ARGS__))
    if (op->segment == reg_fs)
        PART("XBOX_FS_BASE");
    if (op->base)
        PART("%s", read_register(op->base));
    if (op->index && op->scale > 1)
        PART("%s * %d", read_register(op->index), op->scale);
    else if (op->index)
        PART("%s", read_register(op->index));
    if (op->value && op->negative)
        PART("%d", (int32_t)op->value);
    else if (op->value)
        PART("%s", number(op->value));
#undef PART
    return used ? text("%s", all) : "0";
}

static const char *memory(int size)
{
    return size == 1 ? "MEM8" : size == 2 ? "MEM16" : "MEM32";
}

static const char *signed_memory(int size)
{
    return size == 1 ? "SMEM8" : size == 2 ? "SMEM16" : size == 8 ? "SMEM64" : "SMEM32";
}

int op_width(const Op *op)
{
    if (op->type == OP_MEMORY)
        return op->size ? op->size : 4;
    if (op->type == OP_REGISTER)
        return register_width(op->reg) && register_width(op->reg) < 4 ? register_width(op->reg) : 4;
    return 0;
}

static const char *read_op(const Op *op)
{
    if (op->type == OP_REGISTER)
        return read_register(op->reg);
    if (op->type == OP_NUMBER)
        return number(op->value);
    return text("%s(%s)", memory(op->size), address_of(op));
}

static const char *write_op(const Op *op, const char *value)
{
    if (op->type == OP_REGISTER)
        return write_register(op->reg, value);
    if (op->type == OP_NUMBER)
        return "/* cannot write to imm */;";
    return text("%s(%s) = %s;", memory(op->size), address_of(op), value);
}

/* The second operand, a number cut to the width of the first one. */
static const char *read_narrow(const Op *ops)
{
    const int width = op_width(&ops[0]) ? op_width(&ops[0]) : 4;

    if (ops[1].type == OP_NUMBER && width < 4)
        return text("((%s) & 0x%Xu)", read_op(&ops[1]), (1u << 8 * width) - 1);
    return read_op(&ops[1]);
}

static bool same_register(const Op *a, const Op *b)
{
    return a->type == OP_REGISTER && b->type == OP_REGISTER && a->reg == b->reg;
}

static bool is_word(const Op *op)
{
    return op->type == OP_REGISTER ? register_width(op->reg) == 2 : op->type == OP_MEMORY && op->size == 2;
}

static bool is_xmm(const Op *op)
{
    return op->type == OP_REGISTER && starts(register_name(op->reg), "xmm");
}

static bool is_mmx(const Op *op)
{
    return op->type == OP_REGISTER && starts(register_name(op->reg), "mm");
}

static bool has_xmm(const Code *code)
{
    for (int i = 0; i < code->count; i++)
        if (is_xmm(&code->ops[i]))
            return true;
    return false;
}

/* Conditions -------------------------------------------------------------- */

static const char *const meanings[] = {
    [CC_E] = "equal / zero", [CC_NE] = "not equal / not zero", [CC_B] = "below (unsigned <)",
    [CC_AE] = "above or equal (unsigned >=)", [CC_BE] = "below or equal (unsigned <=)", [CC_A] = "above (unsigned >)",
    [CC_L] = "less (signed <)", [CC_GE] = "greater or equal (signed >=)", [CC_LE] = "less or equal (signed <=)",
    [CC_G] = "greater (signed >)", [CC_S] = "sign (negative)", [CC_NS] = "not sign (positive)", [CC_O] = "overflow",
    [CC_NO] = "not overflow", [CC_P] = "parity", [CC_NP] = "not parity",
};
static const char *const compare_macros[] = {
    [CC_E] = "CMP_EQ", [CC_NE] = "CMP_NE", [CC_B] = "CMP_B", [CC_AE] = "CMP_AE", [CC_BE] = "CMP_BE",
    [CC_A] = "CMP_A", [CC_L] = "CMP_L", [CC_GE] = "CMP_GE", [CC_LE] = "CMP_LE", [CC_G] = "CMP_G", [CC_NP] = NULL,
};

bool flags_equal(const Flags *a, const Flags *b)
{
    return a->setter == b->setter && a->count == b->count && !memcmp(a->ops, b->ops, sizeof a->ops);
}

static void set_flags(Flags *flags, const Name *setter, const Op *ops, int count)
{
    memset(flags, 0, sizeof *flags);
    flags->setter = setter;
    flags->count = count;
    if (count)
        memcpy(flags->ops, ops, (size_t)count * sizeof *ops);
}

/* test eax, eax asks the same as cmp eax, 0. */
static void set_compare(Flags *flags, const Code *code)
{
    set_flags(flags, code->name, code->ops, code->count);
    if (is(code, "test") && code->count == 2 && same_register(&code->ops[0], &code->ops[1])) {
        flags->setter = name_of("cmp");
        memset(&flags->ops[1], 0, sizeof flags->ops[1]);
        flags->ops[1].type = OP_NUMBER;
    }
}

/* Those the x87 unit and sahf leave in _fa, or a caller in g_eflags. */
static const char *condition_of_eflags(Condition condition, const char *setter)
{
    const char *const flags = !strcmp(setter, "eflags") ? "g_eflags" : "_fa";
    const char *cf = text("(%s & 1u)", flags), *zf = text("(%s & 0x40u)", flags), *pf = text("(%s & 4u)", flags);
    const char *sf = text("((%s >> 7) & 1u)", flags), *of = text("((%s >> 11) & 1u)", flags), *all;

    switch (condition) {
    case CC_A: all = text("(!%s && !%s)", cf, zf); break;
    case CC_AE: all = text("!%s", cf); break;
    case CC_B: all = cf; break;
    case CC_BE: all = text("(%s || %s)", cf, zf); break;
    case CC_E: all = zf; break;
    case CC_NE: all = text("!%s", zf); break;
    case CC_P: all = pf; break;
    case CC_NP: all = text("!%s", pf); break;
    case CC_S: all = sf; break;
    case CC_NS: all = text("!%s", sf); break;
    case CC_O: all = of; break;
    case CC_NO: all = text("!%s", of); break;
    case CC_L: all = text("(%s != %s)", sf, of); break;
    case CC_GE: all = text("(%s == %s)", sf, of); break;
    case CC_LE: all = text("(%s || %s != %s)", zf, sf, of); break;
    case CC_G: all = text("(!%s && %s == %s)", zf, sf, of); break;
    default: return NULL;
    }
    return text("%s /* %s */", all, setter);
}

typedef struct {
    const char *setter, *left, *right, *type;
    int top;                    /* the number of the sign's bit */
} Compared;

/* The overflow flag; NULL when it is not known. */
static const char *overflow_of(const Compared *c)
{
    const char *a, *b, *result, *signs;
    bool same_sign = false;

    if (!strcmp(c->setter, "cmp")) {
        a = c->left;
        b = c->right;
        result = text("(%s) - (%s)", a, b);
    } else if (is_one_of(c->setter, "sub add") && c->right && !strcmp(c->right, "_fb")) {
        same_sign = !strcmp(c->setter, "add");
        a = same_sign ? "(_fa - _fb)" : "(_fa + _fb)";
        b = "_fb";
        result = "_fa";
    } else if (is_one_of(c->setter, "and or xor test")) {
        return "0";
    } else if (strcmp(c->left, "_fa")) {
        return NULL;
    } else if (!strcmp(c->setter, "neg")) {
        return text("(_fa == 0x%Xu)", 1u << c->top);
    } else if (is_one_of(c->setter, "adc sbb")) {
        return "_fb";
    } else if (!strcmp(c->setter, "shr")) {
        return text("((%s)(_fa << 1) >> %d)", c->type, c->top);
    } else if (is_one_of(c->setter, "shl sal")) {
        return text("(((%s)(_fa) >> %d) ^ (uint32_t)(_cf != 0))", c->type, c->top);
    } else if (!strcmp(c->setter, "sar")) {
        return "0";
    } else {
        return NULL;
    }
    signs = text("((%s)(%s) ^ (%s)(%s))", c->type, a, c->type, b);
    if (same_sign)
        signs = text("((%s)~%s)", c->type, signs);
    return text("(((%s)(%s & ((%s)(%s) ^ (%s)(%s)))) >> %d)", c->type, signs, c->type, a, c->type, result, c->top);
}

static const char *condition_of_compare(Condition condition, const Compared *c)
{
    const char *const sign = text("((%s)((%s)(%s) - (%s)(%s)) >> %d)", c->type, c->type, c->left, c->type, c->right,
                                  c->top);

    if (compare_macros[condition])
        return text("%s(%s, %s)", compare_macros[condition], c->left, c->right);
    switch (condition) {
    case CC_S: return text("(%s != 0)", sign);
    case CC_NS: return text("(%s == 0)", sign);
    case CC_P: return text("RECOMP_PARITY8((%s) - (%s))", c->left, c->right);
    case CC_NP: return text("(!RECOMP_PARITY8((%s) - (%s)))", c->left, c->right);
    default: return NULL;
    }
}

static const char *condition_of_test(Condition condition, const Compared *c)
{
    if (condition == CC_E || condition == CC_NE || condition == CC_L || condition == CC_S)
        return text("%s(%s, %s)", condition == CC_E ? "TEST_Z" : condition == CC_NE ? "TEST_NZ" : "TEST_S", c->left,
                    c->right);
    if (compare_macros[condition])
        return text("%s(%s & %s, 0)", compare_macros[condition], c->left, c->right);
    switch (condition) {
    case CC_NS:
        return text("(%s((%s) & (%s)) >= 0)", c->top == 7 ? "(int8_t)" : c->top == 15 ? "(int16_t)" : "(int32_t)",
                    c->left, c->right);
    case CC_P: return text("RECOMP_PARITY8((%s) & (%s))", c->left, c->right);
    case CC_NP: return text("(!RECOMP_PARITY8((%s) & (%s)))", c->left, c->right);
    default: return NULL;
    }
}

static const char *compare_to_zero(Condition condition, const char *value, const char *signed_value)
{
    switch (condition) {
    case CC_E: return text("(%s == 0)", value);
    case CC_NE: return text("(%s != 0)", value);
    case CC_S: return text("(%s < 0)", signed_value);
    case CC_NS: return text("(%s >= 0)", signed_value);
    default: return NULL;
    }
}

static const char *condition_of_bit(Condition condition, const Flags *flags, const Compared *c)
{
    const char *bit;

    if (condition != CC_B && condition != CC_AE)
        return NULL;
    if (flags->setter->kind & CHANGES_BIT)
        return condition == CC_B ? "_cf" : "!_cf";
    if (!c->right)
        return NULL;
    if (flags->ops[0].type == OP_MEMORY && flags->ops[1].type != OP_NUMBER) {
        const char *base = address_of(&flags->ops[0]), *offset = read_op(&flags->ops[1]);

        bit = text("((MEM32((%s) + (((int32_t)(%s) >> 5) * 4)) >> ((%s) & 31)) & 1)", base, offset, offset);
    } else {
        bit = text("((%s >> (%s & 31)) & 1)", c->left, c->right);
    }
    return condition == CC_B ? bit : text("!%s", bit);
}

const char *condition_text(Condition condition, const Flags *flags)
{
    const char *const setter = flags->setter->text;
    const uint32_t kind = flags->setter->kind;
    const bool is_signed = condition == CC_L || condition == CC_LE || condition == CC_G || condition == CC_GE
                           || condition == CC_S;
    Compared c = { .setter = setter };
    const char *overflow, *signed_left;
    int width;

    if (condition == CC_NONE)
        return NULL;
    if (!strcmp(setter, "__zf_from_dest"))
        return condition == CC_E || condition == CC_NE ? compare_to_zero(condition, read_op(&flags->ops[0]), NULL) : NULL;
    if (!strcmp(setter, "__cf_only"))
        return condition == CC_B ? "_cf" : condition == CC_AE ? "!_cf" : NULL;
    if (is_one_of(setter, "cmp test bsf bsr") && flags->count >= 2) {
        c.left = is_signed ? "_fas" : "_fa";
        c.right = is_signed ? "_fbs" : "_fb";
    } else if (kind & KEEPS_RESULT && flags->count) {
        c.left = "_fa";
        if (flags->count >= 2)
            c.right = is_one_of(setter, "add sub") ? "_fb" : read_op(&flags->ops[1]);
    } else if (flags->count) {
        c.left = read_op(&flags->ops[0]);
        c.right = flags->count >= 2 ? read_op(&flags->ops[1]) : NULL;
    }
    if (kind & COMPARES_FLOATS || is_one_of(setter, "sahf eflags"))
        return condition_of_eflags(condition, setter);
    if (!c.left)
        return NULL;
    if (kind & COMPARES_SSE)
        fail("Near %08X: a condition after %s is something only the toolkit translates.", current.start, setter);
    signed_left = !strcmp(c.left, "_fa") ? "_fas" : text("(int32_t)%s", c.left);
    width = op_width(&flags->ops[0]);
    if (!width && flags->count > 1)
        width = op_width(&flags->ops[1]);
    c.top = width == 1 ? 7 : width == 2 ? 15 : 31;
    c.type = width == 1 ? "uint8_t" : width == 2 ? "uint16_t" : "uint32_t";

    if (condition == CC_O || condition == CC_NO) {
        overflow = overflow_of(&c);
        if (overflow)
            return text(condition == CC_O ? "(%s != 0)" : "(%s == 0)", overflow);
    }
    if (is_one_of(setter, "sub add and or xor") && !strcmp(c.left, "_fa") && (condition == CC_P || condition == CC_NP))
        return condition == CC_P ? "RECOMP_PARITY8(_fa)" : "(!RECOMP_PARITY8(_fa))";
    if (is_one_of(setter, "bsf bsr"))
        return condition == CC_E || condition == CC_NE ? compare_to_zero(condition, c.left, NULL) : NULL;
    if (!strcmp(setter, "cmp"))
        return condition_of_compare(condition, &c);
    if (!strcmp(setter, "test"))
        return condition_of_test(condition, &c);
    if (is_one_of(setter, "imul mul"))
        return condition == CC_O || condition == CC_B ? "(_fa != 0)"
               : condition == CC_NO || condition == CC_AE ? "(_fa == 0)" : NULL;
    if (kind & KEEPS_RESULT && !strcmp(c.left, "_fa")) {
        if (condition == CC_P || condition == CC_NP)
            return condition == CC_P ? "RECOMP_PARITY8(_fa)" : "!RECOMP_PARITY8(_fa)";
        overflow = overflow_of(&c);
        if (overflow) {
            const char *less = text("((_fas < 0) != (%s != 0))", overflow);

            switch (condition) {
            case CC_L: return less;
            case CC_GE: return text("!%s", less);
            case CC_LE: return text("(_fa == 0 || %s)", less);
            case CC_G: return text("(_fa != 0 && !%s)", less);
            default: break;
            }
        }
    }
    if (kind & TRACKS_CARRY)
        switch (condition) {
        case CC_B: return "_cf";
        case CC_AE: return "!_cf";
        case CC_BE: return text("(_cf || %s == 0)", c.left);
        case CC_A: return text("(!_cf && %s != 0)", c.left);
        default: break;
        }
    if (is_one_of(setter, "sub add adc sbb shl shr sar shld shrd xadd"))
        return compare_to_zero(condition, c.left, signed_left);
    if (is_one_of(setter, "and or xor"))
        switch (condition) {
        case CC_B: return "0";
        case CC_AE: return "1";
        case CC_BE: return text("(%s == 0)", c.left);
        case CC_A: return text("(%s != 0)", c.left);
        default: return compare_to_zero(condition, c.left, signed_left);
        }
    if (is_one_of(setter, "dec inc")) {
        static const char less[] = "((_fas < 0) != (_fb != 0))";

        switch (condition) {
        case CC_B: return "_cf";
        case CC_AE: return "!_cf";
        case CC_A: return "(!_cf && _fa != 0)";
        case CC_BE: return "(_cf || _fa == 0)";
        case CC_L: return less;
        case CC_GE: return text("!%s", less);
        case CC_LE: return text("(%s || _fa == 0)", less);
        case CC_G: return text("(!%s && _fa != 0)", less);
        case CC_O: return "(_fb != 0)";
        case CC_NO: return "(_fb == 0)";
        case CC_P: return "RECOMP_PARITY8(_fa)";
        case CC_NP: return "!RECOMP_PARITY8(_fa)";
        default: return compare_to_zero(condition, "_fa", "_fas");
        }
    }
    if (!strcmp(setter, "neg"))
        switch (condition) {
        case CC_BE: return "1";
        case CC_A: return "0";
        case CC_B: return text("(%s != 0)", c.left);
        case CC_AE: return text("(%s == 0)", c.left);
        default: return compare_to_zero(condition, c.left, signed_left);
        }
    if (is_one_of(setter, "rol ror rcl rcr"))
        return condition == CC_B ? "_cf" : condition == CC_AE ? "!_cf" : NULL;
    if (is_one_of(setter, "bt bts btr btc"))
        return condition_of_bit(condition, flags, &c);
    if (is_one_of(setter, "cmpxchg cmpxchg8b"))
        return condition == CC_E ? "(_fa == _fb)" : condition == CC_NE ? "(_fa != _fb)" : NULL;
    if (strstr(setter, "cmps") || strstr(setter, "scas"))
        switch (condition) {
        case CC_E: return "(_flags != 0)";
        case CC_NE: return "(_flags == 0)";
        case CC_B: return "_cf";
        case CC_AE: return "!_cf";
        case CC_BE: return "(_cf || _flags != 0)";
        case CC_A: return "(!_cf && _flags == 0)";
        default: return NULL;
        }
    return NULL;
}

void publish_flags(Lines *out, const Flags *flags, const char *note)
{
    static const struct {
        Condition condition;
        unsigned bit;
    } all[] = { { CC_B, 1 }, { CC_P, 4 }, { CC_E, 0x40 }, { CC_S, 0x80 }, { CC_O, 0x800 } };
    const char *bits = NULL;
    unsigned mask = 0;

    if (!flags->setter || !strcmp(flags->setter->text, "eflags"))
        return;
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        const char *value = condition_text(all[i].condition, flags);

        if (!value)
            continue;
        mask |= all[i].bit;
        bits = text("%s%s((%s) ? 0x%Xu : 0u)", bits ? bits : "", bits ? " | " : "", value, all[i].bit);
    }
    if (bits)
        put(out, text("g_eflags = (g_eflags & ~0x%Xu) | %s; /* %s */", mask, bits, note));
}

bool compares_repeated(const Code *code)
{
    static const char *const forms[] = { "cmpsb", "cmpsw", "cmpsd", "scasb", "scasw", "scasd" };

    if (code->name->kind & IS_REPEATED)
        for (size_t i = 0; i < sizeof forms / sizeof *forms; i++)
            if (strstr(code->name->text, forms[i]) || strstr(code->operands, forms[i]))
                return true;
    return false;
}

void follow_flags(const Code *code, Flags *flags)
{
    const uint32_t kind = code->name->kind;
    const char *const name = code->name->text;

    if (kind & COMPARES_STRINGS && !has_xmm(code))
        set_flags(flags, code->name, code->ops, code->count);
    else if (kind & NAMED_SSE_COMPARE)
        ;
    else if (kind & SETS_FLAGS)
        set_compare(flags, code);
    else if (is_one_of(name, "stc clc cmc"))
        set_flags(flags, name_of("__cf_only"), NULL, 0);
    else if (!strcmp(name, "popfd"))
        set_flags(flags, name_of("eflags"), NULL, 0);
    else if (kind & FLAGS_UNDEFINED)
        set_flags(flags, NULL, NULL, 0);
    else if (!strcmp(name, "lock xadd") || !strcmp(name, "lock cmpxchg") || !strcmp(name, "lock cmpxchg8b"))
        set_flags(flags, name_of(name + 5), code->ops, code->count);
    else if (kind & SETS_EFLAGS)
        set_compare(flags, code);
    else if (kind & IS_CALL)
        set_flags(flags, name_of("eflags"), NULL, 0);
    else if (kind & FLAGS_STAY)
        ;
    else if (kind & COMPARES_FLOATS || !strcmp(name, "sahf"))
        set_flags(flags, code->name, code->ops, code->count);
    else if (*name == 'f' || *name == 'j' || kind & (IS_CMOV | IS_SETCC))
        ;
    else if (kind & IS_REPEATED) {
        if (compares_repeated(code))
            set_flags(flags, code->name, code->ops, code->count);
    } else
        set_flags(flags, NULL, NULL, 0);
}

/* Numbers ----------------------------------------------------------------- */

static const char *mask_of(int size)
{
    return size == 1 ? "0xFFu" : size == 2 ? "0xFFFFu" : "0xFFFFFFFFu";
}

static const char *cast_of(int size)
{
    return size == 1 ? "(int8_t)" : size == 2 ? "(int16_t)" : "(int32_t)";
}

static int width_or_4(const Op *op)
{
    return op_width(op) ? op_width(op) : 4;
}

static const char *keep_result(const Op *op, const char *name)
{
    const int size = op_width(op);

    return text("_fa = (uint32_t)(%s) & %s; _fas = (int32_t)%s(_fa); /* %s result */", read_op(op), mask_of(size),
                cast_of(size), name);
}

static void lift_binary(Lines *out, const Code *code)
{
    const char *const name = code->name->text;
    const Op *ops = code->ops;
    const char *left = read_op(&ops[0]), *right = read_narrow(ops);
    const char sign = !strcmp(name, "add") ? '+' : !strcmp(name, "sub") ? '-' : !strcmp(name, "and") ? '&'
                      : !strcmp(name, "or") ? '|' : '^';

    if (sign == '^' && same_register(&ops[0], &ops[1])) {
        if (current.needs_carry)
            put(out, "_cf = 0; /* xor clears CF */");
        put(out, text("%s /* xor self */", write_op(&ops[0], "0")));
        put(out, keep_result(&ops[0], name));
        return;
    }
    if (sign == '+' || sign == '-') {
        const int size = op_width(&ops[0]);

        put(out, text("_fb = (uint32_t)(%s) & %s; _fbs = (int32_t)%s(_fb); /* %s source, before the write */",
                      read_op(&ops[1]), mask_of(size), cast_of(size), name));
    }
    if (current.needs_carry) {
        if (sign == '+')
            put(out, text("_cf = (int)((((uint64_t)(%s) + (uint64_t)(%s)) >> %d) & 1);", left, right,
                          8 * width_or_4(&ops[0])));
        else if (sign == '-')
            put(out, text("_cf = (int)((uint32_t)(%s) < (uint32_t)(%s));", left, right));
        else
            put(out, "_cf = 0; /* logical op clears CF */");
    }
    put(out, write_op(&ops[0], text("%s %c %s", left, sign, right)));
    put(out, keep_result(&ops[0], name));
}

static void lift_step(Lines *out, const Code *code)
{
    const Op *op = &code->ops[0];
    const bool up = is(code, "inc");
    const char *value = read_op(op);
    const int size = width_or_4(op);

    if (op->type == OP_REGISTER && is_register32(op->reg))
        put(out, text("%s%s;", value, up ? "++" : "--"));
    else
        put(out, write_op(op, text("%s %c 1", value, up ? '+' : '-')));
    put(out, text("_fa = (uint32_t)(%s) & %s;", value, mask_of(size)));
    put(out, text("_fas = (int32_t)%s(_fa); _fb = (_fa == 0x%Xu); /* %s result/SF/OF; CF unchanged */", cast_of(size),
                  (1u << (8 * size - 1)) - !up, code->name->text));
}

static void lift_neg(Lines *out, const Code *code, bool keep_carry)
{
    const char *value = read_op(&code->ops[0]);

    if (keep_carry || current.needs_carry)
        put(out, text("_cf = (int)((%s) != 0);", value));
    put(out, write_op(&code->ops[0], text("(uint32_t)(0u - (uint32_t)(%s))", value)));
    put(out, keep_result(&code->ops[0], "neg"));
}

static void lift_with_carry(Lines *out, const Code *code)
{
    const Op *ops = code->ops;
    const bool adds = is(code, "adc");
    const char *left = read_op(&ops[0]), *right = read_narrow(ops);
    const int width = 8 * width_or_4(&ops[0]);

    if (!adds && same_register(&ops[0], &ops[1]))
        put(out, text("%s /* sbb self (CF extend) */ _fb = 0;", write_op(&ops[0], "_cf ? 0xFFFFFFFF : 0")));
    else if (adds)
        put(out, text("{ uint64_t _t = (uint64_t)(%s) + (uint64_t)(%s) + (uint64_t)_cf; _cf = (int)((_t >> %d) & 1);"
                      " _fb = (((uint32_t)(%s) ^ (uint32_t)_t) & ((uint32_t)(%s) ^ (uint32_t)_t)) >> %d & 1u;"
                      " %s }  /* adc */",
                      left, right, width, left, right, width - 1, write_op(&ops[0], "(uint32_t)_t")));
    else
        put(out, text("{ uint64_t _t = (uint64_t)(%s) - (uint64_t)(%s) - (uint64_t)_cf; _cf = (int)((_t >> %d) & 1);"
                      " _fb = (((uint32_t)(%s) ^ (uint32_t)(%s)) & ((uint32_t)(%s) ^ (uint32_t)_t)) >> %d & 1u;"
                      " %s }  /* sbb */",
                      left, right, width, left, right, left, width - 1, write_op(&ops[0], "(uint32_t)_t")));
    put(out, keep_result(&ops[0], adds ? "adc" : "sbb"));
}

static void lift_double_shift(Lines *out, const Code *code)
{
    const Op *ops = code->ops;
    const bool left = is(code, "shld");
    const char *to = read_op(&ops[0]), *from = read_op(&ops[1]);
    const int width = 8 * width_or_4(&ops[0]);

    put(out, text("{ uint32_t _c = (uint32_t)(%s) & 31u; if (_c && _c < %du) { %s %s } }  /* %s */", read_op(&ops[2]),
                  width, write_op(&ops[0], text(left ? "(%s << _c) | (%s >> (%d - _c))" : "(%s >> _c) | (%s << (%d - _c))",
                                                to, from, width)),
                  keep_result(&ops[0], code->name->text), code->name->text));
}

static void lift_product(Lines *out, const Op *op, bool is_signed)
{
    const int width = 8 * width_or_4(op);
    const char *narrow = text("%s%d_t", is_signed ? "int" : "uint", width), *wide = is_signed ? "int64_t" : "uint64_t";
    const char *overflow = is_signed ? text("_r != (%s)(%s)_r", wide, narrow) : text("(_r >> %d) != 0", width);

    put(out, text("{ %s _r = (%s)(%s)eax * (%s)(%s)(%s);", wide, wide, narrow, wide, narrow, read_op(op)));
    put(out, text("  _fa = (%s);%s %s }", overflow, current.needs_carry ? " _cf = (int)_fa;" : "",
                  width == 8 ? "SET_LO16(eax, _r);"
                  : width == 16 ? "SET_LO16(eax, _r); SET_LO16(edx, (uint64_t)_r >> 16);"
                                : "eax = (uint32_t)_r; edx = (uint32_t)((uint64_t)_r >> 32);"));
}

static void lift_imul(Lines *out, const Code *code)
{
    const char *a, *b, *cast = cast_of(width_or_4(&code->ops[0]));

    if (code->count == 1) {
        lift_product(out, &code->ops[0], true);
        return;
    }
    a = read_op(&code->ops[code->count - 2]);
    b = read_op(&code->ops[code->count - 1]);
    put(out, text("_fa = ((int64_t)%s(%s) * (int64_t)%s(%s) != (int64_t)%s((uint32_t)(%s) * (uint32_t)(%s)));", cast, a,
                  cast, b, cast, a, b));
    put(out, write_op(&code->ops[0], text("(uint32_t)((int32_t)%s * (int32_t)%s)", a, b)));
}

static void lift_divide(Lines *out, const Code *code)
{
    const char *by = read_op(&code->ops[0]);
    const int width = width_or_4(&code->ops[0]);

    if (is(code, "div")) {
        if (width == 1) {
            put(out, text("{ uint32_t _n = LO16(eax), _d = (uint8_t)(%s);", by));
            put(out, "  SET_LO8(eax, _n / _d); SET_HI8(eax, _n % _d); } /* div r/m8 */");
        } else if (width == 2) {
            put(out, text("{ uint32_t _n = ((uint32_t)LO16(edx) << 16) | LO16(eax), _d = (uint16_t)(%s);", by));
            put(out, "  SET_LO16(eax, _n / _d); SET_LO16(edx, _n % _d); } /* div r/m16 */");
        } else {
            put(out, text("{ uint64_t _dividend = ((uint64_t)edx << 32) | eax; uint32_t _d = (uint32_t)(%s);", by));
            put(out, "  eax = (uint32_t)(_dividend / _d);");
            put(out, "  edx = (uint32_t)(_dividend % _d); }");
        }
        return;
    }
    if (width == 1) {
        put(out, text("{ int32_t _n = (int16_t)LO16(eax), _d = (int8_t)(%s);", by));
        put(out, "  SET_LO8(eax, (uint32_t)(_n / _d)); SET_HI8(eax, (uint32_t)(_n % _d)); } /* idiv r/m8 */");
    } else if (width == 2) {
        put(out, text("{ int32_t _n = (int32_t)(((uint32_t)LO16(edx) << 16) | LO16(eax)), _d = (int16_t)(%s);", by));
        put(out, "  SET_LO16(eax, (uint32_t)(_n / _d)); SET_LO16(edx, (uint32_t)(_n % _d)); } /* idiv r/m16 */");
    } else {
        put(out, text("{ int64_t _dividend = ((int64_t)(int32_t)edx << 32) | eax; int32_t _d = (int32_t)(%s);", by));
        put(out, "  eax = (uint32_t)((int32_t)(_dividend / _d));");
        put(out, "  edx = (uint32_t)((int32_t)(_dividend % _d)); }");
    }
}

static void lift_shift(Lines *out, const Code *code)
{
    const Op *op = &code->ops[0];
    const bool arithmetic = is(code, "sar"), right = arithmetic || is(code, "shr");
    const int width = 8 * width_or_4(op);
    const char *value = read_op(op), *by = text("((%s) & 31u)", read_op(&code->ops[1]));

    if (arithmetic) {
        value = text("(int32_t)(int%d_t)(%s)", width, value);
        if (current.needs_carry)
            put(out, text("if (%s) _cf = (int)(((uint32_t)(%s) >> (((%s) - 1) & 31u)) & 1);", by, value, by));
        put(out, write_op(op, text("(uint32_t)((%s) >> %s)", value, by)));
        put(out, keep_result(op, "sar"));
        return;
    }
    if (current.needs_carry)
        put(out, text("if (%s) _cf = (int)(((uint32_t)(%s) >> (%s)) & 1u);", by, value,
                      right ? text("((%s) - 1) & 31u", by) : text("(%d - (%s)) & 31u", width, by)));
    put(out, write_op(op, text("(uint32_t)(%s) %s %s", value, right ? ">>" : "<<", by)));
    put(out, keep_result(op, "shift"));
}

static void lift_rotate(Lines *out, const Code *code)
{
    const Op *op = &code->ops[0];
    const char *const name = code->name->text;
    const char *value = read_op(op), *by = read_op(&code->ops[1]);
    const int width = 8 * width_or_4(op);

    if (name[1] == 'c') {
        put(out, text("{ uint32_t _rcv = RC_ROT((uint32_t)(%s), (unsigned)(%s), &_cf, %d, %d);", value, by, width,
                      name[2] == 'l'));
        put(out, text("  %s } /* %s */", write_op(op, "_rcv"), name));
        return;
    }
    put(out, write_op(op, text("%s%d(%s, %s)", name[2] == 'l' ? "ROL" : "ROR", width, value, by)));
    if (current.needs_carry)
        put(out, text("if ((%s) & 31u) _cf = (int)%s;", by,
                      name[2] == 'l' ? text("((%s) & 1u)", value) : text("(((%s) >> %d) & 1u)", value, width - 1)));
}

/* cmp and test; `flags` already holds them as they count. */
static void lift_compare(Lines *out, const Flags *flags)
{
    const Op *ops = flags->ops;
    const char *left = read_op(&ops[0]), *right = read_op(&ops[1]), *const name = flags->setter->text;
    int size = op_width(&ops[0]) ? op_width(&ops[0]) : op_width(&ops[1]);

    if (size != 1 && size != 2)
        size = 4;
    put(out, text("_fa = (uint32_t)(%s) & %s; _fb = (uint32_t)(%s) & %s;", left, mask_of(size), right, mask_of(size)));
    put(out, text("_fas = (int32_t)%s(_fa); _fbs = (int32_t)%s(_fb); /* %s %s, %s (%d-bit) */", cast_of(size),
                  cast_of(size), name, left, right, 8 * size));
    if (current.needs_carry)
        put(out, !strcmp(name, "cmp") && !(ops[1].type == OP_NUMBER && !ops[1].value)
                     ? "_cf = (int)(_fa < _fb);" : "_cf = 0; /* nothing borrows from zero */");
}

static void lift_bit_test(Lines *out, const Code *code)
{
    const Op *to = &code->ops[0], *bit = &code->ops[1];
    const char *const name = code->name->text;
    const char *word, *index;
    const bool far_bit = to->type == OP_MEMORY && bit->type != OP_NUMBER;

    if (far_bit) {
        const char *offset = read_op(bit);

        word = text("MEM32((%s) + (((int32_t)(%s) >> 5) * 4))", address_of(to), offset);
        index = text("((%s) & 31)", offset);
    } else {
        word = read_op(to);
        index = bit->type == OP_NUMBER ? text("(%s)", number(bit->value)) : text("(%s & 31)", read_op(bit));
    }
    if (current.needs_carry)
        put(out, text("_cf = (int)((%s >> %s) & 1u); /* %s: CF = bit */", word, index, name));
    if (name[2]) {
        const char *changed = text(name[2] == 'r' ? "(%s & ~(1u << %s))" : name[2] == 's' ? "(%s | (1u << %s))"
                                                                                         : "(%s ^ (1u << %s))", word, index);

        put(out, far_bit ? text("%s = %s; /* %s */", word, changed, name)
                         : text("%s /* %s */", write_op(to, changed), name));
    } else if (!current.needs_carry) {
        put(out, text("/* bt %s: no CF consumer */", code->operands));
    }
}

static void lift_bit_scan(Lines *out, const Code *code)
{
    const int width = 8 * width_or_4(&code->ops[1]);
    const char *to = read_op(&code->ops[0]);

    put(out, text("{ uint32_t _bs_v = (uint32_t)(%s); int _bs_i;", read_op(&code->ops[1])));
    put(out, text("  _fa = _bs_v; _fb = 0; _fas = (int32_t)_fa; _fbs = 0; /* %s: ZF = src == 0 */", code->name->text));
    put(out, "  if (_bs_v) {");
    put(out, is(code, "bsr") ? text("    for (_bs_i = %d; _bs_i >= 0; _bs_i--)", width - 1)
                             : text("    for (_bs_i = 0; _bs_i < %d; _bs_i++)", width));
    put(out, "      if (_bs_v & (1u << _bs_i)) break;");
    put(out, text("    %s;", write_op(&code->ops[0], "(uint32_t)_bs_i")));
    put(out, text("  } else { (void)(%s); } }", to));
}

static void lift_atomic(Lines *out, const Code *code, const char *name)
{
    const char *address;

    if (code->ops[0].type != OP_MEMORY || op_width(&code->ops[0]) != 4 || !is_one_of(name, "xadd cmpxchg"))
        leave_to_toolkit(code);
    address = address_of(&code->ops[0]);
    if (!strcmp(name, "xadd")) {
        put(out, text("{ uint32_t _add = %s;", read_op(&code->ops[1])));
        put(out, text("  uint32_t _old = RECOMP_ATOMIC_ADD32(XBOX_PTR(%s), _add);", address));
        put(out, text("  _fa = _old + _add; _fas = (int32_t)_fa; /* %s result */", code->name->text));
        put(out, text("  %s }  /* %s */", write_op(&code->ops[1], "_old"), code->name->text));
        return;
    }
    put(out, "{ uint32_t _cmp = eax;");
    put(out, text("  uint32_t _old = RECOMP_ATOMIC_CAS32(XBOX_PTR(%s), _cmp, %s);", address, read_op(&code->ops[1])));
    put(out, "  _fa = _old; _fb = _cmp;");
    put(out, "  _fas = (int32_t)_fa; _fbs = (int32_t)_fb;");
    put(out, text("  if (_old != _cmp) eax = _old; }  /* %s */", code->name->text));
}

/* Moving ------------------------------------------------------------------ */

static const char *widen(const Op *op, bool is_signed)
{
    const int size = op->type == OP_MEMORY ? op->size : register_width(op->reg);

    if (is_signed && op->type == OP_MEMORY)
        return text("(uint32_t)(int32_t)%s(%s)", signed_memory(size), address_of(op));
    if (size == 1 || size == 2)
        return text("%s%d(%s)", is_signed ? "SX" : "ZX", 8 * size, read_op(op));
    return read_op(op);
}

static void lift_pop(Lines *out, const Op *op)
{
    if (is_word(op))
        put(out, text("{ uint16_t _tmp = MEM16(esp); esp += 2; %s }", write_op(op, "_tmp")));
    else if (op->type != OP_REGISTER)
        put(out, text("{ uint32_t _tmp; POP32(esp, _tmp); %s }", write_op(op, "_tmp")));
    else if (is_segment(op->reg))
        put(out, text("{ uint32_t _tmp; POP32(esp, _tmp); } /* pop %s - segment register */", register_name(op->reg)));
    else
        put(out, text("POP32(esp, %s);", register_name(op->reg)));
}

static void lift_rep_compare(Lines *out, const char *name, const char *first, const char *second, int step, bool esi)
{
    put(out, text("{ int32_t _st = RECOMP_DF_STEP(%d);", step));
    put(out, "while (ecx != 0) {");
    put(out, text("    _flags = (%s == %s);", first, second));
    if (current.needs_carry)
        put(out, text("    _cf = (%s < %s);", first, second));
    put(out, esi ? "    esi += _st; edi += _st; ecx--;" : "    edi += _st; ecx--;");
    put(out, strstr(name, "repne") || strstr(name, "repnz") ? "    if (_flags) break;" : "    if (!_flags) break;");
    put(out, text("} } /* %s */", name));
}

static void lift_repeated(Lines *out, const char *name)
{
    const char last = name[strlen(name) - 1];
    const int size = last == 'b' ? 1 : last == 'w' ? 2 : 4;
    const char *wide = memory(size);

    if (strstr(name, "movs")) {
        put(out, text("{ uint64_t _n = (uint64_t)ecx * %du;", size));
        put(out, "if (!g_df && esi < 0xFD000000u && edi < 0xFD000000u && (uint64_t)esi + _n <= 0xFD000000u"
                 " && (uint64_t)edi + _n <= 0xFD000000u) {");
        put(out, "  uint8_t *_d = (uint8_t*)XBOX_PTR(edi), *_s = (uint8_t*)XBOX_PTR(esi);");
        put(out, "  if ((uint64_t)edi + _n <= esi || (uint64_t)esi + _n <= edi) memcpy(_d, _s, (size_t)_n);");
        put(out, text("  else { uint32_t _i; for (_i = 0; _i < ecx; _i++) %s(edi + _i*%du) = %s(esi + _i*%du); }", wide,
                      size, wide, size));
        put(out, text("  esi += ecx * %du; edi += ecx * %du; }", size, size));
        put(out, text("else { uint32_t _i; int32_t _st = RECOMP_DF_STEP(%d);", size));
        put(out, text("  for (_i = 0; _i < ecx; _i++) %s(edi + _i*_st) = %s(esi + _i*_st);", wide, wide));
        put(out, "  esi += ecx * _st; edi += ecx * _st; }");
        put(out, text("ecx = 0; } /* %s */", name));
    } else if (strstr(name, "stosb")) {
        put(out, "if (!g_df) { memset((void*)XBOX_PTR(edi), (uint8_t)eax, ecx); edi += ecx; }");
        put(out, "else { uint32_t _i; for (_i = 0; _i < ecx; _i++) MEM8(edi - _i) = LO8(eax); edi -= ecx; }");
        put(out, "ecx = 0; /* rep stosb */");
    } else if (strstr(name, "stos")) {
        put(out, text("{ uint32_t _i; int32_t _st = RECOMP_DF_STEP(%d); for (_i = 0; _i < ecx; _i++)"
                      " %s(edi + _i*_st) = %s; edi += ecx * _st; }", size, wide, size == 4 ? "eax" : "LO16(eax)"));
        put(out, size == 4 ? "ecx = 0; /* rep stosd */" : "ecx = 0; /* rep stosw */");
    } else if (strstr(name, "cmps")) {
        lift_rep_compare(out, name, text("%s(esi)", wide), text("%s(edi)", wide), size, true);
    } else if (strstr(name, "scas")) {
        lift_rep_compare(out, name, size == 1 ? "LO8(eax)" : size == 2 ? "LO16(eax)" : "eax", text("%s(edi)", wide),
                         size, false);
    } else {
        put(out, text("/* %s */", name));
    }
}

static const char *string_step(const char *name)
{
    static const char *const all[][2] = {
        { "movsb", "MEM8(edi) = MEM8(esi); esi += RECOMP_DF_STEP(1); edi += RECOMP_DF_STEP(1); /* movsb */" },
        { "movsw", "MEM16(edi) = MEM16(esi); esi += RECOMP_DF_STEP(2); edi += RECOMP_DF_STEP(2); /* movsw */" },
        { "movsd", "MEM32(edi) = MEM32(esi); esi += RECOMP_DF_STEP(4); edi += RECOMP_DF_STEP(4); /* movsd */" },
        { "stosb", "MEM8(edi) = LO8(eax); edi += RECOMP_DF_STEP(1); /* stosb */" },
        { "stosw", "MEM16(edi) = LO16(eax); edi += RECOMP_DF_STEP(2); /* stosw */" },
        { "stosd", "MEM32(edi) = eax; edi += RECOMP_DF_STEP(4); /* stosd */" },
        { "lodsb", "SET_LO8(eax, MEM8(esi)); esi += RECOMP_DF_STEP(1); /* lodsb */" },
        { "lodsw", "SET_LO16(eax, MEM16(esi)); esi += RECOMP_DF_STEP(2); /* lodsw */" },
        { "lodsd", "eax = MEM32(esi); esi += RECOMP_DF_STEP(4); /* lodsd */" },
    };

    for (size_t i = 0; i < sizeof all / sizeof *all; i++)
        if (!strcmp(all[i][0], name))
            return all[i][1];
    return NULL;
}

/* Calls and jumps --------------------------------------------------------- */

static bool is_outside(uint32_t address)
{
    return address < current.start || address >= current.end;
}

static void lift_call(Lines *out, const Code *code)
{
    const bool cleans = caller_cleans(code->address);
    const uint32_t back = code->address + code->size;

    if (code->has_target && code->target) {
        const char *name = call_name(code->target);
        const bool helper = is_seh_helper(code->target);

        if (helper)
            put(out, "g_seh_ebp = ebp; /* publish frame to SEH helper */");
        if (current.publishes_ebp) {
            put(out, "g_ebp = ebp; /* frame stays current across calls */");
            put(out, "g_seh_ebp = ebp;");
        }
        if (code->target == setjmp_function)
            put(out, text("{ int _sjv = setjmp(*recomp_setjmp_slot(MEM32(esp)));"
                          " if (_sjv) { ebp = g_seh_ebp; eax = (uint32_t)_sjv; }"
                          " else { PUSH32(esp, 0x%08Xu); %s(); } } /* setjmp 0x%08X */", back, name, code->target));
        else if (code->target == longjmp_function)
            put(out, text("if (!recomp_guest_longjmp(MEM32(esp), MEM32(esp + 4)))"
                          " { PUSH32(esp, 0x%08Xu); %s(); } /* longjmp 0x%08X */", back, name, code->target));
        else
            put(out, text("PUSH32(esp, 0x%08Xu); RECOMP_ABI_CALL(0x%08Xu, %s); /* call 0x%08X */", back, code->target,
                          name, code->target));
        if (helper)
            put(out, "ebp = g_seh_ebp; /* read back frame from SEH helper */");
        return;
    }
    if (!code->count)
        leave_to_toolkit(code);
    put(out, text("%s{ uint32_t _icall_target = %s; PUSH32(esp, 0x%08Xu); %s(_icall_target, _icall_esp, 0x%08Xu); }"
                  " /* indirect call */", current.publishes_ebp ? "g_ebp = ebp; g_seh_ebp = ebp; " : "",
                  read_op(&code->ops[0]), back, cleans ? "RECOMP_ICALL_SAFE_AT_CC" : "RECOMP_ICALL_SAFE_AT",
                  code->address));
}

static void lift_return(Lines *out, const Code *code)
{
    const char *frame = current.publishes_ebp ? "g_ebp = ebp; g_seh_ebp = ebp; "
                        : is_seh_helper(current.start) ? "g_seh_ebp = ebp; " : "";

    if (code->count && code->ops[0].type == OP_NUMBER)
        put(out, text("%sesp += %u; return; /* ret %u */", frame, 4 + code->ops[0].value, code->ops[0].value));
    else
        put(out, text("%sesp += 4; return; /* ret */", frame));
}

/* The table is read from the file as it stands there, as far as its words are code. */
static int table_words(uint32_t table, int most, uint32_t *targets)
{
    const Section *section = section_at(table);
    size_t offset;
    int count = 0;

    if (!section || table - section->address >= section->file_size)
        return 0;
    offset = section->file_at + (table - section->address);
    for (int i = 0; i < most && offset + 4 <= image.file_size; i++, offset += 4) {
        const uint8_t *bytes = image.file + offset;
        const uint32_t target = (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16
                                | (uint32_t)bytes[3] << 24;
        const Section *home = section_at(target);

        if (!target)
            continue;
        if (!home || !home->executable || is_one_of(home->name, ".data .data1 .rdata"))
            break;
        targets[count++] = target;
    }
    return count;
}

static int leading_cases(const uint32_t *targets, int count)
{
    int cases = 0;

    while (cases < count && !is_outside(targets[cases]))
        cases++;
    return cases;
}

int switch_targets(const Op *op, uint32_t *targets, int room)
{
    enum { MOST = 256 };
    const uint32_t table = op->value;
    uint32_t words[MOST], first;
    int count, below;

    if (op->type != OP_MEMORY || !table || op->negative || !(op->index || op->base) || room < 2 * MOST)
        return 0;
    count = leading_cases(targets, table_words(table, MOST, targets));
    if (count >= 2 || (count == 1 && word_at(table, &first) && first == targets[0] && word_at(table + 4, &first) && !first))
        return count;
    /* The index may start at 1, or count down from the last word. */
    below = leading_cases(words, table_words(table + 4, MOST, words));
    if (below >= 2) {
        memcpy(targets, words, (size_t)below * sizeof *words);
        return below;
    }
    for (below = 0; below < MOST && table_words(table - 4 - 4 * (uint32_t)below, 1, &words[below]);)
        below++;
    below = leading_cases(words, below);
    memcpy(targets + count, words, (size_t)below * sizeof *words);
    return count + below >= 2 ? count + below : 0;
}

static void lift_choice(Lines *out, List *targets, const char *first_line)
{
    put(out, first_line);
    for (size_t i = 0; i < targets->count; i++)
        if (!i || targets->at[i] != targets->at[i - 1])
            put(out, text("if (_jt == 0x%08Xu) goto loc_%08X;", targets->at[i], targets->at[i]));
    put(out, "g_seh_ebp = ebp; RECOMP_ITAIL(_jt); return; }");
}

static void lift_jump(Lines *out, const Code *code)
{
    static List inside;
    uint32_t targets[512];
    int count;

    if (code->has_target && code->target) {
        put(out, is_outside(code->target) ? text("g_seh_ebp = ebp; %s(); return; /* tail jmp 0x%08X */",
                                                 call_name(code->target), code->target)
                                          : text("goto loc_%08X;", code->target));
        return;
    }
    if (!code->count)
        leave_to_toolkit(code);
    inside.count = 0;
    count = switch_targets(&code->ops[0], targets, 512);
    if (count) {
        size_t different = 0;

        for (int i = 0; i < count; i++)
            list_add(&inside, targets[i]);
        list_sort(&inside);
        for (size_t i = 0; i < inside.count; i++)
            different += !i || inside.at[i] != inside.at[i - 1];
        lift_choice(out, &inside, text("{ uint32_t _jt = %s; /* switch: %d entries, %zu targets */",
                                       read_op(&code->ops[0]), count, different));
        return;
    }
    for (size_t i = 0; code->ops[0].type == OP_REGISTER && i < current.number_refs->count; i++)
        if (!is_outside(current.number_refs->at[i]))
            list_add(&inside, current.number_refs->at[i]);
    if (inside.count) {
        list_sort(&inside);
        lift_choice(out, &inside, text("{ uint32_t _jt = %s; /* intra-function indirect jmp: %zu targets */",
                                       read_op(&code->ops[0]), inside.count));
        return;
    }
    put(out, text("g_seh_ebp = ebp; RECOMP_ITAIL(%s); return; /* indirect tail jmp */", read_op(&code->ops[0])));
}

static const char *conditional_jump(const Code *code, const char *condition)
{
    const char *name = code->name->text, *meaning = meanings[code->name->condition];

    if (is_outside(code->target))
        return text("if (%s) { g_seh_ebp = ebp; %s(); return; } /* %s: %s */", condition, call_name(code->target), name,
                    meaning);
    return text("if (%s) goto loc_%08X; /* %s: %s */", condition, code->target, name, meaning);
}

/* A jump on a condition whose flags are not known here. */
static void lift_branch(Lines *out, const Code *code)
{
    const char *name = code->name->text, *condition;

    if (!code->has_target || !code->target || starts(name, "loop"))
        leave_to_toolkit(code);
    if (is_one_of(name, "jecxz jcxz")) {
        condition = !strcmp(name, "jecxz") ? "ecx == 0" : "LO16(ecx) == 0";
        put(out, is_outside(code->target) ? text("if (%s) { g_seh_ebp = ebp; %s(); return; } /* %s */", condition,
                                                 call_name(code->target), name)
                                          : text("if (%s) goto loc_%08X; /* %s */", condition, code->target, name));
        return;
    }
    condition = !current.needs_carry ? "_flags" : code->name->condition == CC_B ? "_cf"
                : code->name->condition == CC_AE ? "!_cf" : "_flags";
    condition = text("%s /* %s: %s */", condition, name, meanings[code->name->condition]);
    put(out, is_outside(code->target) ? text("if (%s) { g_seh_ebp = ebp; %s(); return; }", condition,
                                             call_name(code->target))
                                      : text("if (%s) goto loc_%08X;", condition, code->target));
}

/* Vectors ----------------------------------------------------------------- */

static void lift_mmx(Lines *out, const Code *code)
{
    static const char binary[] = "paddb paddw paddd psubb psubw psubd paddsb paddsw psubsb psubsw paddusb psubusb "
                                 "paddusw psubusw pmullw pmulhw pmaddwd pavgb pavgw pminsw pmaxsw pminub pmaxub "
                                 "pmulhuw pcmpeqb pcmpeqw pcmpeqd pcmpgtb pcmpgtw pcmpgtd punpcklbw punpckhbw "
                                 "punpcklwd punpckhwd punpckldq punpckhdq packsswb packuswb packssdw psadbw pand pandn "
                                 "por pxor";
    const char *const name = code->name->text, *to = register_name(code->ops[0].reg), *value = NULL;
    const Op *first = &code->ops[0], *from = &code->ops[1];
    char macro[32] = "MMX_";

    for (size_t i = 0; name[i] && i < sizeof macro - 5; i++)
        macro[4 + i] = (char)toupper((unsigned char)name[i]);
    if (code->count < 2)
        leave_to_toolkit(code);
    if (is_mmx(from))
        value = register_name(from->reg);
    else if (from->type == OP_MEMORY)
        value = text("MMX_MEM(%s)", address_of(from));
    if (is_one_of(name, binary) && is_mmx(first) && value) {
        put(out, text("%s = %s(%s, %s); /* %s */", to, macro, to, value, name));
    } else if (is_one_of(name, "psllw psrlw psraw pslld psrld psrad psllq psrlq") && is_mmx(first)) {
        put(out, text("%s = %s(%s, %s); /* %s */", to, macro, to,
                      from->type == OP_NUMBER ? text("%uu", from->value & 0xFF) : text("%s.q", value), name));
    } else if (!strcmp(name, "cvtpi2ps") && is_xmm(first) && value) {
        put(out, text("%s = XMM_FROM_PI(%s, %s); /* cvtpi2ps */", to, to, value));
    } else if (is_one_of(name, "cvtps2pi cvttps2pi") && is_mmx(first) && is_xmm(from)) {
        put(out, text("%s = MMX_FROM_PS(%s.f[0], %s.f[1], %d); /* %s */", to, register_name(from->reg),
                      register_name(from->reg), name[3] == 't', name));
    } else if (!strcmp(name, "pshufw") && is_mmx(first) && value) {
        put(out, text("%s = MMX_PSHUFW(%s, %uu); /* pshufw */", to, value, code->ops[2].value & 0xFF));
    } else if (is_one_of(name, "movq movd") && is_mmx(first)) {
        if (is_mmx(from))
            put(out, text("%s = %s; /* %s */", to, value, name));
        else if (from->type == OP_MEMORY && !strcmp(name, "movq"))
            put(out, text("%s = %s; /* movq */", to, value));
        else if (from->type == OP_MEMORY)
            put(out, text("%s = MMX_FROM32(MEM32(%s)); /* movd */", to, address_of(from)));
        else
            put(out, text("%s = MMX_FROM32(%s); /* movd */", to, register_name(from->reg)));
    } else if (is_one_of(name, "movq movd movntq") && is_mmx(from)) {
        if (first->type == OP_MEMORY && strcmp(name, "movd"))
            put(out, text("MMX_STORE(%s, %s); /* %s */", address_of(first), value, name));
        else if (first->type == OP_MEMORY)
            put(out, text("MEM32(%s) = %s.ud[0]; /* movd */", address_of(first), value));
        else
            put(out, text("%s = %s.ud[0]; /* movd */", to, value));
    } else {
        leave_to_toolkit(code);
    }
}

static const char *read_vector(const Op *op)
{
    return is_xmm(op) ? register_name(op->reg) : op->type == OP_MEMORY ? text("XMM_MEM(%s)", address_of(op)) : NULL;
}

static const char *write_vector(const Op *op, const char *value)
{
    return is_xmm(op) ? text("%s = %s;", register_name(op->reg), value)
                      : text("XMM_STORE(%s, %s);", address_of(op), value);
}

static const char *read_scalar(const Op *op, bool is_double)
{
    if (is_xmm(op))
        return text("%s.%c[0]", register_name(op->reg), is_double ? 'd' : 'f');
    return text(op->size == 8 ? "MEMD(%s)" : "MEMF(%s)", address_of(op));
}

static bool lift_sse(Lines *out, const Code *code, const char *name)
{
    static const char *const helpers[][2] = {
        { "addps", "XMM_ADD" }, { "subps", "XMM_SUB" }, { "mulps", "XMM_MUL" }, { "divps", "XMM_DIV" },
        { "minps", "XMM_MIN" }, { "maxps", "XMM_MAX" }, { "xorps", "XMM_XOR" }, { "andps", "XMM_AND" },
        { "orps", "XMM_OR" }, { "andnps", "XMM_ANDN" }, { "movlhps", "XMM_MOVE_LOW_TO_HIGH" },
        { "movhlps", "XMM_MOVE_HIGH_TO_LOW" }, { "unpcklps", "XMM_UNPACK_LOW" }, { "unpckhps", "XMM_UNPACK_HIGH" },
    };
    const Op *to = &code->ops[0], *from = &code->ops[1];
    const char *a, *b;

    if (code->count < 2)
        return false;
    a = read_vector(to);
    b = read_vector(from);
    if (is_one_of(name, "movaps movups movapd movupd") && a && b) {
        put(out, text("%s /* %s */", write_vector(to, b), name));
        return true;
    }
    if (is_one_of(name, "movlps movhps")) {
        const char *half = name[3] == 'l' ? "LOW" : "HIGH";

        if (is_xmm(to) && from->type == OP_MEMORY)
            put(out, text("XMM_LOAD_%s(%s, %s); /* %s */", half, a, address_of(from), name));
        else if (to->type == OP_MEMORY && is_xmm(from))
            put(out, text("XMM_STORE_%s(%s, %s); /* %s */", half, address_of(to), b, name));
        else
            return false;
        return true;
    }
    if (is_one_of(name, "movss movsd")) {
        const bool is_double = name[4] == 'd';

        if (is_xmm(to) && from->type == OP_MEMORY)
            put(out, text("%s = %s(%s); /* %s */", a, is_double ? "XMM_SCALAR_DOUBLE" : "XMM_SCALAR",
                          read_scalar(from, is_double), name));
        else if (is_xmm(from))
            put(out, text("%s = %s; /* %s */", read_scalar(to, is_double), read_scalar(from, is_double), name));
        else
            return false;
        return true;
    }
    if (is_one_of(name, "cvtss2si cvttss2si") && (is_xmm(from) || from->type == OP_MEMORY)) {
        put(out, text("%s /* %s */",
                      write_op(to, text("(uint32_t)recomp_cvt_si32((double)%s, g_mxcsr, %d)", read_scalar(from, false),
                                        name[3] == 't')), name));
        return true;
    }
    if (!strcmp(name, "xorps") && is_xmm(to) && same_register(to, from)) {
        put(out, text("%s = XMM_ZERO(); /* %s self = zero */", a, name));
        return true;
    }
    if (!strcmp(name, "shufps") && code->count >= 3 && a && b) {
        put(out, text("%s /* %s */", write_vector(to, text("XMM_SHUFFLE(%s, %s, %s)", a, b, number(code->ops[2].value))),
                      name));
        return true;
    }
    for (size_t i = 0; i < sizeof helpers / sizeof *helpers; i++)
        if (!strcmp(helpers[i][0], name) && a && b) {
            put(out, text("%s /* %s */", write_vector(to, text("%s(%s, %s)", helpers[i][1], a, b)), name));
            return true;
        }
    return false;
}

/* The x87 unit ------------------------------------------------------------ */

static int stack_index(const Op *op)
{
    const char *digits = register_name(op->reg);

    digits += strcspn(digits, "0123456789");
    return *digits ? atoi(digits) : 0;
}

static const char *stack_place(int index)
{
    return index == 0 ? "fp_top()" : index == 1 ? "fp_st1()" : text("g_fp_stack[(g_fp_top + %d) & 7]", index);
}

static const char *read_float(const Op *op)
{
    return text(op->size == 8 ? "MEMD(%s)" : "MEMF(%s)", address_of(op));
}

static void lift_float_arithmetic(Lines *out, const Code *code)
{
    const char *const name = code->name->text;
    const Op *ops = code->ops;
    const bool pops = ends(name, "p"), integer = name[1] == 'i', reverse = strchr(name + 4, 'r') != NULL;
    const char first = name[integer ? 2 : 1], second = name[integer ? 3 : 2];
    const char sign = first == 'a' ? '+' : first == 's' ? '-' : first == 'm' ? '*' : '/';
    const char *to, *from;

    (void)second;
    if (!code->count)
        leave_to_toolkit(code);
    if (ops[0].type == OP_MEMORY) {
        to = "fp_top()";
        from = integer ? text("(double)%s(%s)", ops[0].size == 2 ? "SMEM16" : "SMEM32", address_of(&ops[0]))
                       : read_float(&ops[0]);
    } else if (code->count >= 2) {
        to = stack_place(stack_index(&ops[0]));
        from = stack_place(stack_index(&ops[1]));
    } else {
        to = pops ? stack_place(stack_index(&ops[0])) : "fp_top()";
        from = pops ? "fp_top()" : stack_place(stack_index(&ops[0]));
    }
    put(out, text("%s = RECOMP_FP_PC(%s %c %s);%s /* %s %s */", to, reverse ? from : to, sign, reverse ? to : from,
                  pops && ops[0].type != OP_MEMORY ? " fp_pop();" : "", name, code->operands));
}

static void lift_float_store(Lines *out, const Code *code)
{
    const Op *op = &code->ops[0];
    const char *const name = code->name->text, *pop = ends(name, "p") ? " fp_pop();" : "";

    if (op->type == OP_REGISTER) {
        const int index = stack_index(op);
        const char *store = index ? text("%s = fp_top();", stack_place(index)) : NULL;

        put(out, text("%s%s%s /* %s st(%d) */", store ? store : "", store && *pop ? " " : "",
                      *pop ? "fp_pop();" : store ? "" : "(void)0;", name, index));
    } else if (op->size == 4) {
        put(out, text("MEMF(%s) = (float)fp_top();%s /* %s */", address_of(op), pop, name));
    } else if (op->size == 8) {
        put(out, text("MEMD(%s) = fp_top();%s /* %s */", address_of(op), pop, name));
    } else if (op->size == 10) {
        const char *address = address_of(op);

        put(out, text("{ uint64_t _m; uint16_t _se = recomp_f80_store(fp_top(), &_m); MEM32(%s) = (uint32_t)_m;"
                      " MEM32((%s) + 4) = (uint32_t)(_m >> 32); MEM16((%s) + 8) = _se; }%s /* %s tbyte */", address,
                      address, address, pop, name));
    } else {
        leave_to_toolkit(code);
    }
}

static void lift_float_load(Lines *out, const Code *code)
{
    const Op *op = &code->ops[0];
    const char *address;

    if (op->type == OP_REGISTER) {
        put(out, text("{ double _t = %s; fp_push(_t); } /* fld %s */", stack_place(stack_index(op)), code->operands));
        return;
    }
    address = address_of(op);
    if (op->size == 4)
        put(out, text("fp_push(MEMF(%s)); /* fld float */", address));
    else if (op->size == 8)
        put(out, text("fp_push(MEMD(%s)); /* fld double */", address));
    else if (op->size == 10)
        put(out, text("fp_push(recomp_f80_load(((uint64_t)MEM32((%s) + 4) << 32) | MEM32(%s), MEM16((%s) + 8)));"
                      " /* fld tbyte */", address, address, address));
    else
        leave_to_toolkit(code);
}

static void lift_float_compare(Lines *out, const Code *code)
{
    const char *const name = code->name->text;
    const Op *op = &code->ops[0];
    const char *with = !code->count ? "fp_st1()" : op->type == OP_REGISTER ? stack_place(stack_index(op))
                       : name[1] == 'i' ? text("(double)%s(%s)", signed_memory(op->size), address_of(op)) : read_float(op);

    if (code->name->kind & COMPARES_FLOATS) {
        put(out, text("_fa = RECOMP_FCMP_CC(RECOMP_FCMP(fp_top(), %s)) >> 8;%s /* %s */", with,
                      ends(name, "pi") || ends(name, "ip") ? " fp_pop();" : "", name));
        if (current.needs_carry)
            put(out, "_cf = _fa & 1u;");
        return;
    }
    put(out, text("g_fp_cmp = RECOMP_FCMP(fp_top(), %s); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp);%s /* %s %s */", with,
                  ends(name, "pp") ? " fp_pop(); fp_pop();" : ends(name, "p") ? " fp_pop();" : "", name,
                  code->operands));
}

/* An operand size prefix asks for the short form of the saved state. */
static bool has_size_prefix(const Code *code, uint8_t opcode)
{
    const Section *section = section_at(code->address);
    const uint8_t *bytes = section->data + (code->address - section->address);

    for (int i = 0; i < code->size && bytes[i] != opcode; i++)
        if (bytes[i] == 0x66)
            return true;
    return false;
}

static void lift_float(Lines *out, const Code *code)
{
    static const char *const simple[][2] = {
        { "fincstp", "g_fp_top = (g_fp_top + 1) & 7; /* fincstp */" },
        { "fdecstp", "g_fp_top = (g_fp_top - 1) & 7; /* fdecstp */" },
        { "fninit", "recomp_fninit(); /* fninit */" },
        { "fchs", "fp_top() = -fp_top(); /* fchs */" },
        { "fabs", "fp_top() = fabs(fp_top()); /* fabs */" },
        { "fsqrt", "fp_top() = RECOMP_FP_PC(sqrt(fp_top())); /* fsqrt */" },
        { "fsin", "if (recomp_fp_trig_in_range(fp_top())) fp_top() = recomp_x87_sin(fp_top()); /* fsin */" },
        { "fcos", "if (recomp_fp_trig_in_range(fp_top())) fp_top() = recomp_x87_cos(fp_top()); /* fcos */" },
        { "fsincos", "if (recomp_fp_trig_in_range(fp_top())) { double _c; fp_top() = recomp_x87_sincos(fp_top(), &_c);"
                     " fp_push(_c); } /* fsincos */" },
        { "fptan", "if (recomp_fp_trig_in_range(fp_top())) { double _a = fp_top(); fp_top() = recomp_x87_tan(_a);"
                   " fp_push(isfinite(_a) ? 1.0 : _a - _a); } /* fptan */" },
        { "fpatan", "{ fp_st1() = recomp_atan2(fp_st1(), fp_top()); fp_pop(); } /* fpatan */" },
        { "fyl2x", "{ fp_st1() = fp_st1() * recomp_log2(fp_top()); fp_pop(); } /* fyl2x */" },
        { "f2xm1", "fp_top() = recomp_expm1(fp_top() * 0.69314718055994530942); /* f2xm1 */" },
        { "fprem", "fp_top() = recomp_fprem(fp_top(), fp_st1(), 0); /* fprem */" },
        { "fprem1", "fp_top() = recomp_fprem(fp_top(), fp_st1(), 1); /* fprem1 */" },
        { "fscale", "fp_top() = recomp_fscale(fp_top(), fp_st1()); /* fscale */" },
        { "frndint", "fp_top() = recomp_frndint(fp_top(), g_fp_control_word); /* frndint */" },
        { "fldpi", "fp_push(3.14159265358979323846); /* fldpi */" },
        { "fldl2e", "fp_push(1.44269504088896340736); /* fldl2e */" },
        { "fldl2t", "fp_push(3.32192809488736234787); /* fldl2t */" },
        { "fldlg2", "fp_push(0.30102999566398119521); /* fldlg2 */" },
        { "fldln2", "fp_push(0.69314718055994530942); /* fldln2 */" },
        { "ftst", "g_fp_cmp = RECOMP_FCMP(fp_top(), 0.0); g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp); /* ftst */" },
        { "fxam", "g_fp_cc = recomp_fxam(fp_top()); /* fxam */" },
        { "fldz", "fp_push(0.0); /* fldz */" }, { "fld1", "fp_push(1.0); /* fld1 */" },
    };
    static const char status[] = "(uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc)";
    const char *const name = code->name->text;
    const Op *op = &code->ops[0];
    const bool in_memory = code->count && op->type == OP_MEMORY;

    for (size_t i = 0; i < sizeof simple / sizeof *simple; i++)
        if (!strcmp(simple[i][0], name)) {
            put(out, simple[i][1]);
            return;
        }
    if (is_one_of(name, "fnclex fclex fnop fwait"))
        put(out, text("/* %s: x87 exception flags are not modelled */", name));
    else if (is_one_of(name, "fnsave frstor fnstenv fldenv") && in_memory)
        put(out, text("recomp_%s(%s, %d); /* %s %s */", name, address_of(op),
                      has_size_prefix(code, is_one_of(name, "fnsave frstor") ? 0xDD : 0xD9), name, code->operands));
    else if (!strcmp(name, "fld") && code->count)
        lift_float_load(out, code);
    else if (is_one_of(name, "fst fstp") && code->count)
        lift_float_store(out, code);
    else if (!strcmp(name, "fild") && in_memory)
        put(out, text("fp_push((double)%s(%s)); /* fild */", signed_memory(op->size), address_of(op)));
    else if (is_one_of(name, "fist fistp fisttp") && in_memory)
        put(out, text("%s(%s) = (int%d_t)recomp_fist(fp_top(), %s, %d);%s /* %s */", signed_memory(op->size),
                      address_of(op), 8 * op->size, !strcmp(name, "fisttp") ? "0x0C00u" : "g_fp_control_word",
                      8 * op->size, strcmp(name, "fist") ? " fp_pop();" : "", name));
    else if (is_one_of(name, "fadd faddp fsub fsubp fsubr fsubrp fmul fmulp fdiv fdivp fdivr fdivrp fiadd fisub fisubr "
                             "fimul fidiv fidivr"))
        lift_float_arithmetic(out, code);
    else if (!strcmp(name, "fxch")) {
        const char *place = stack_place(code->count ? stack_index(&code->ops[code->count - 1]) : 1);

        put(out, text("{ double _t = fp_top(); fp_top() = %s; %s = _t; } /* fxch %s */", place, place, code->operands));
    } else if (is_one_of(name, "fcom fcomp fcompp fucom fucomp fucompp ficom ficomp")
               || code->name->kind & COMPARES_FLOATS)
        lift_float_compare(out, code);
    else if (!strcmp(name, "fnstsw") && is_one_of(code->operands, "ax eax"))
        put(out, text("eax = (eax & 0xFFFF0000u) | (uint32_t)%s; /* fnstsw ax <- fpu status */", status));
    else if (!strcmp(name, "fnstsw") && in_memory)
        put(out, text("MEM16(%s) = %s; /* fnstsw %s */", address_of(op), status, code->operands));
    else if (!strcmp(name, "fnstcw") && in_memory)
        put(out, text("MEM16(%s) = g_fp_control_word; /* fnstcw %s */", address_of(op), code->operands));
    else if (!strcmp(name, "fldcw") && in_memory)
        put(out, text("g_fp_control_word = MEM16(%s); /* fldcw %s */", address_of(op), code->operands));
    else
        leave_to_toolkit(code);
}

/* All of them ------------------------------------------------------------- */

static void lift_port(Lines *out, const Code *code)
{
    const bool reads = is(code, "in");
    const Op *data = &code->ops[!reads], *port = &code->ops[reads];
    const char *which;

    if (code->count != 2 || data->type != OP_REGISTER || port->type == OP_MEMORY)
        leave_to_toolkit(code);
    which = port->type == OP_NUMBER ? text("0x%02Xu", port->value & 0xFF) : "(edx & 0xFFFFu)";
    if (reads)
        put(out, text("%s /* in %s */", write_register(data->reg, text("xbox_PortIn(%s, %d)", which, op_width(data))),
                      code->operands));
    else
        put(out, text("xbox_PortOut(%s, (uint32_t)(%s), %d); /* out %s */", which, read_op(data), op_width(data),
                      code->operands));
}

static void lift_instruction(Lines *out, const Code *code)
{
    static const char *const simple[][2] = {
        { "pushal", "{ uint32_t _pa_esp = esp; PUSH32(esp, eax); PUSH32(esp, ecx); PUSH32(esp, edx); PUSH32(esp, ebx);"
                    " PUSH32(esp, _pa_esp); PUSH32(esp, ebp); PUSH32(esp, esi); PUSH32(esp, edi); } /* pushal */" },
        { "popal", "POP32(esp, edi); POP32(esp, esi); POP32(esp, ebp); esp += 4; POP32(esp, ebx); POP32(esp, edx);"
                   " POP32(esp, ecx); POP32(esp, eax); /* popal */" },
        { "wait", "/* wait - FPU sync */" },
        { "cdq", "edx = ((int32_t)eax < 0) ? 0xFFFFFFFF : 0; /* cdq */" },
        { "cwd", "SET_LO16(edx, (LO16(eax) & 0x8000u) ? 0xFFFFu : 0u); /* cwd */" },
        { "cwde", "eax = SX16(eax); /* cwde */" },
        { "cbw", "SET_LO16(eax, SX8(eax)); /* cbw */" },
        { "int3", "/* int3: debug-trap slide byte, stepped over */" },
        { "cld", "g_df = 0; /* cld */" },
        { "std", "g_df = 1; /* std */" },
        { "emms", "(void)0; /* emms - empty MMX state */" },
        { "wbinvd", "(void)0; /* wbinvd: coherent host memory, no separate guest cache */" },
        { "cpuid", "{ uint32_t _id[4]; xbox_Cpuid(eax, ecx, _id); eax = _id[0]; ebx = _id[1]; ecx = _id[2];"
                   " edx = _id[3]; } /* cpuid */" },
    };
    /* The toolkit has more than it knows itself to be without. */
    static const char known_to_toolkit[] =
        "lahf pushfd popfd xlat stmxcsr ldmxcsr cmpxchg8b femms lock_xadd ucomiss ucomisd comiss comisd cmpps cmpss";
    const char *name = code->name->text;
    const uint32_t kind = code->name->kind;
    const Op *ops = code->ops;
    bool mmx = !strcmp(name, "cvtpi2ps");
    Flags flags;

    for (int i = 0; i < code->count; i++)
        mmx |= is_mmx(&ops[i]);
    for (size_t i = 0; i < sizeof simple / sizeof *simple; i++)
        if (!strcmp(simple[i][0], name)) {
            put(out, simple[i][1]);
            return;
        }
    if (!strcmp(name, "nop") || (!strcmp(name, "lea") && ops[0].type == OP_REGISTER && ops[1].type == OP_MEMORY
                                 && ops[1].base == ops[0].reg && !ops[1].index && !ops[1].value)) {
        put(out, "/* nop */");
    } else if (!strcmp(name, "mov")) {
        put(out, write_op(&ops[0], read_op(&ops[1])));
        if (ops[0].type == OP_REGISTER && ops[0].reg == reg_ebp && ops[1].type == OP_REGISTER && ops[1].reg == reg_esp) {
            put(out, "g_ebp = ebp; /* publish frame for frameless callees */");
            put(out, "g_seh_ebp = ebp;");
        }
    } else if (is_one_of(name, "movzx movsx")) {
        put(out, write_op(&ops[0], widen(&ops[1], name[3] == 's')));
    } else if (!strcmp(name, "lea")) {
        put(out, write_op(&ops[0], address_of(&ops[1])));
    } else if (!strcmp(name, "xchg")) {
        put(out, text("{ uint32_t _tmp = %s;", read_op(&ops[0])));
        put(out, write_op(&ops[0], read_op(&ops[1])));
        put(out, text("%s }", write_op(&ops[1], "_tmp")));
    } else if (!strcmp(name, "push")) {
        put(out, text(is_word(&ops[0]) ? "esp -= 2; MEM16(esp) = (uint16_t)(%s);" : "PUSH32(esp, %s);", read_op(&ops[0])));
    } else if (!strcmp(name, "pop")) {
        lift_pop(out, &ops[0]);
    } else if (is_one_of(name, "add sub and or xor")) {
        lift_binary(out, code);
    } else if (is_one_of(name, "inc dec")) {
        lift_step(out, code);
    } else if (!strcmp(name, "not")) {
        put(out, write_op(&ops[0], text("~%s", read_op(&ops[0]))));
    } else if (!strcmp(name, "imul")) {
        lift_imul(out, code);
    } else if (!strcmp(name, "mul")) {
        lift_product(out, &ops[0], false);
    } else if (is_one_of(name, "div idiv")) {
        lift_divide(out, code);
    } else if (is_one_of(name, "sbb adc")) {
        lift_with_carry(out, code);
    } else if (is_one_of(name, "shl sal shr sar")) {
        lift_shift(out, code);
    } else if (kind & ROTATES) {
        lift_rotate(out, code);
    } else if (is_one_of(name, "cmp test")) {
        set_compare(&flags, code);
        lift_compare(out, &flags);
    } else if (kind & IS_CALL) {
        lift_call(out, code);
    } else if (kind & IS_RETURN) {
        lift_return(out, code);
    } else if (kind & IS_JUMP) {
        lift_jump(out, code);
    } else if (kind & IS_BRANCH) {
        lift_branch(out, code);
    } else if (starts(name, "rep ") || starts(name, "repe ") || starts(name, "repne ")) {
        lift_repeated(out, name);
    } else if (string_step(name) && !has_xmm(code)) {
        put(out, string_step(name));
    } else if (kind & COMPARES_STRINGS && !has_xmm(code)) {
        put(out, "{ uint32_t _rc = ecx; ecx = 1;");
        lift_repeated(out, text("repe %s", name));
        put(out, "ecx = _rc; }");
    } else if (!strcmp(name, "bswap")) {
        put(out, text("%s = BSWAP32(%s); /* bswap */", read_op(&ops[0]), read_op(&ops[0])));
    } else if (is_one_of(name, "bt btr bts btc")) {
        lift_bit_test(out, code);
    } else if (!strcmp(name, "int") && code->count && ops[0].value == 0x2D) {
        put(out, "recomp_debug_service(eax, ecx); /* int 0x2d */");
    } else if (!strcmp(name, "leave")) {
        put(out, "esp = ebp;");
        put(out, "POP32(esp, ebp); /* leave */");
    } else if (!strcmp(name, "sahf")) {
        put(out, "_fa = ((eax >> 8) & 0xD5u) | (_fb << 11); /* sahf */");
        if (current.needs_carry)
            put(out, "_cf = _fa & 1u;");
    } else if (is_one_of(name, "shld shrd")) {
        lift_double_shift(out, code);
    } else if (!strcmp(name, "xlatb")) {
        put(out, "SET_LO8(eax, MEM8(ebx + LO8(eax))); /* xlatb */");
    } else if (kind & IS_SETCC && code->name->condition != CC_O && code->name->condition != CC_NO) {
        put(out, write_op(&ops[0], text("_flags /* %s */", name)));
    } else if (mmx) {
        lift_mmx(out, code);
    } else if (lift_sse(out, code, is_one_of(name, "movntps movntpd movntdq") ? "movaps" : name)) {
        ;
    } else if (*name == 'f') {
        lift_float(out, code);
    } else if (starts(name, "prefetch") || is_one_of(name, "sfence lfence mfence")) {
        put(out, text("(void)0; /* %s: cache/ordering hint, nothing to model */", name));
    } else if (is_one_of(name, "stc clc cmc")) {
        put(out, !current.needs_carry ? text("/* %s: no adc/sbb in this function consumes CF */", name)
                                      : text("_cf = %s; /* %s */", *name == 's' ? "1" : name[1] == 'l' ? "0" : "!_cf", name));
    } else if (!strcmp(name, "rdtsc")) {
        put(out, "{ uint64_t _tsc = xbox_ReadTimeStampCounter();");
        put(out, "  eax = (uint32_t)_tsc; edx = (uint32_t)(_tsc >> 32); }  /* rdtsc */");
    } else if (is_one_of(name, "in out")) {
        lift_port(out, code);
    } else if (is_one_of(name, "bsf bsr")) {
        lift_bit_scan(out, code);
    } else if (is_one_of(name, "xadd cmpxchg") || (starts(name, "lock ") && is_one_of(name + 5, "xadd cmpxchg"))) {
        lift_atomic(out, code, starts(name, "lock ") ? name + 5 : name);
    } else if (has_xmm(code) || kind & (IS_CMOV | IS_SETCC) || is_one_of(name, known_to_toolkit)) {
        leave_to_toolkit(code);
    } else {
        const char *whole = *code->operands ? text("%s %s", name, code->operands) : name;

        map_set(&not_lifted, code->address, 1);
        put(out, text("RECOMP_UNIMPL(\"%s\", 0x%08Xu); /* TODO: %s */", whole, code->address, whole));
    }
}

void lift_block(Lines *out, const Block *block, Flags *flags)
{
    for (size_t i = 0; i < block->count; i++) {
        const Code *code = block->code[i], *next = i + 1 < block->count ? block->code[i + 1] : NULL;
        const uint32_t kind = code->name->kind;
        const char *condition;

        if (publishes_flags(code->address))
            publish_flags(out, flags, "flags across call boundary");
        if (next && is_one_of(code->name->text, "cmp test") && next->name->kind & IS_BRANCH
            && !publishes_flags(next->address)) {
            Flags compared;

            set_compare(&compared, code);
            condition = condition_text(next->name->condition, &compared);
            if (condition) {
                const char *jump = conditional_jump(next, condition);

                lift_compare(out, &compared);
                put(out, jump);
                *flags = compared;
                i++;
                continue;
            }
        }
        if (flags->setter && (kind & (IS_CMOV | IS_FCMOV) || is_one_of(code->name->text, "lahf pushfd loop loope loopne")))
            leave_to_toolkit(code);
        if (flags->setter && kind & (IS_BRANCH | IS_SETCC)
            && (condition = condition_text(code->name->condition, flags))) {
            if (kind & IS_BRANCH)
                put(out, conditional_jump(code, condition));
            else
                put(out, text("%s /* %s */", write_op(&code->ops[0], text("(%s) ? 1 : 0", condition)), code->name->text));
            continue;
        }
        if (is(code, "sahf")) {
            condition = flags->setter ? condition_text(CC_O, flags) : NULL;
            put(out, text("_fb = (%s) != 0; /* SAHF preserves OF */", condition ? condition : "0"));
        }
        if (is(code, "neg")) {
            size_t after = i + 1;

            while (after < block->count && block->code[after]->name->kind & FLAGS_STAY
                   && !(block->code[after]->name->kind & (IS_BRANCH | IS_JUMP | IS_CALL | IS_RETURN)))
                after++;
            lift_neg(out, code, after < block->count && is_one_of(block->code[after]->name->text, "sbb adc"));
        } else {
            if (compares_repeated(code) && flags->setter && (condition = condition_text(CC_E, flags)))
                put(out, text("_flags = (%s) ? 1 : 0; /* ZF in: a zero count keeps it */", condition));
            lift_instruction(out, code);
        }
        follow_flags(code, flags);
        if (kind & IS_CALL && current.needs_carry && returns_flags(code->address))
            put(out, "_cf = g_eflags & 1u; /* callee carry */");
    }
}

bool is_switch_jump(const Code *code)
{
    return strchr(code->operands, '[') && strchr(code->operands, '*');
}
