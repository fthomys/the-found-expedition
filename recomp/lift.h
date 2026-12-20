#ifndef FOUND_EXPEDITION_LIFT_H
#define FOUND_EXPEDITION_LIFT_H

/* From x86 instructions to lines of C, as the toolkit's tools.recomp writes them. Only what
 * the three discs need is here: anything else ends the program, and the toolkit does it. */

#include "recomp.h"

/* code.c ------------------------------------------------------------------ */

/* Text that lives until the next text_clear(). */
const char *text(const char *format, ...);
void text_clear(void);

typedef struct {
    const char **at;
    size_t count, room;
} Lines;
void put(Lines *lines, const char *line);
void put_at(Lines *lines, size_t place, const char *line);

/* What a mnemonic is, going by the toolkit's lists. */
enum {
    IS_CALL = 1 << 0, IS_RETURN = 1 << 1, IS_JUMP = 1 << 2, IS_BRANCH = 1 << 3,
    SETS_FLAGS = 1 << 4, KEEPS_RESULT = 1 << 5, TRACKS_CARRY = 1 << 6, CHANGES_BIT = 1 << 7,
    ZERO_FROM_RESULT = 1 << 8, SETS_EFLAGS = 1 << 9, FLAGS_UNDEFINED = 1 << 10, FLAGS_STAY = 1 << 11,
    COMPARES_STRINGS = 1 << 12, COMPARES_FLOATS = 1 << 13, COMPARES_SSE = 1 << 14, NAMED_SSE_COMPARE = 1 << 15,
    WRITES_FLAGS = 1 << 16, IS_SETCC = 1 << 17, IS_CMOV = 1 << 18, IS_FCMOV = 1 << 19, IS_REPEATED = 1 << 20,
    ENDS_CODE = 1 << 21,        /* int3, ud2, hlt, iret, iretd */
    IS_INTERRUPT_RETURN = 1 << 22,
    SHIFTS = 1 << 23, ROTATES = 1 << 24, NEEDS_CARRY = 1 << 25,
    READS_CARRY = 1 << 26, READS_OTHER = 1 << 27,       /* other: any flag but the carry */
};
typedef enum {
    CC_NONE, CC_E, CC_NE, CC_B, CC_AE, CC_BE, CC_A, CC_L, CC_GE, CC_LE, CC_G, CC_S, CC_NS, CC_O, CC_NO, CC_P, CC_NP
} Condition;
typedef struct {
    const char *text;
    uint32_t kind;
    Condition condition;
} Name;
/* The same text gives the same pointer. */
const Name *name_of(const char *text);
bool is_one_of(const char *name, const char *list);

enum { OP_REGISTER = 1, OP_NUMBER, OP_MEMORY };
typedef struct {
    uint8_t type, reg, base, index, scale, size, segment;
    uint8_t negative;           /* the displacement */
    uint32_t value;             /* a number or a displacement */
} Op;
typedef struct {
    uint32_t address;
    uint8_t size, count;
    bool has_target;
    uint32_t target;            /* of a call or a jump */
    const Name *name;
    const char *operands;
    Op ops[4];
} Code;

void code_start(void);
/* NULL if nothing is there, or if it goes on behind `end`. */
const Code *code_at(uint32_t address, uint32_t end);
const char *register_name(int reg);
/* 1, 2 or 4 bytes; 0 for what is no register for whole numbers. */
int register_width(int reg);
extern int reg_eax, reg_esp, reg_ebp, reg_fs;
bool is_register32(int reg);

/* lift.c ------------------------------------------------------------------ */

typedef struct {
    uint32_t start;
    const Code **code;
    size_t count;
    uint32_t next[260];         /* blocks it goes on to */
    size_t next_count;
} Block;

/* What set the flags last. `setter` is NULL when nothing did. */
typedef struct {
    const Name *setter;
    Op ops[4];
    int count;
} Flags;

/* The function that is being translated. */
typedef struct {
    uint32_t start, end;
    const char *name;
    bool needs_carry, publishes_ebp;
    const List *number_refs;    /* addresses of its own it loads into registers */
} Current;
extern Current current;

extern uint32_t seh_prologs[8], seh_epilog, setjmp_function, longjmp_function;
extern int seh_prolog_count;
bool is_seh_helper(uint32_t address);

/* Of one call or jump: does it take the flags along, and does it bring some back? */
bool publishes_flags(uint32_t address);
bool returns_flags(uint32_t address);
bool caller_cleans(uint32_t address);
const char *call_name(uint32_t address);

bool flags_equal(const Flags *a, const Flags *b);
int op_width(const Op *op);
/* The C expression for a condition; NULL when these flags do not tell. */
const char *condition_text(Condition condition, const Flags *flags);
void publish_flags(Lines *out, const Flags *flags, const char *note);
/* What the flags are after an instruction. */
void follow_flags(const Code *code, Flags *flags);
void lift_block(Lines *out, const Block *block, Flags *flags);
bool is_switch_jump(const Code *code);
int switch_targets(const Op *op, uint32_t *targets, int room);
bool compares_repeated(const Code *code);

extern Map not_lifted;          /* address of each instruction without a translation */

int lift_main(int argc, char **argv);

#endif
