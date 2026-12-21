#ifndef FOUND_EXPEDITION_RECOMP_H
#define FOUND_EXPEDITION_RECOMP_H

/* The translator's own program. Each stage reads and writes the files of the Python
 * toolkit's stage it replaces, so that the two can be compared (docs/architecture.md). */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* util.c ------------------------------------------------------------------ */

/* Says why and ends the program. */
void fail(const char *format, ...);
/* Also told why, by recomp prepare for the launcher. */
extern void (*fail_report)(const char *reason);
void *must(void *memory);

typedef struct {
    uint32_t *at;
    size_t count, room;
} List;
void list_add(List *list, uint32_t value);
void list_sort(List *list);

/* Keeps its keys in the order they came in. */
typedef struct {
    List keys, values;
    uint32_t *slots;
    size_t slot_count;
} Map;
bool map_get(const Map *map, uint32_t key, uint32_t *value);
void map_set(Map *map, uint32_t key, uint32_t value);
void map_clear(Map *map);

uint8_t *read_whole(const char *path, size_t *size);

typedef struct Json Json;
struct Json {
    enum { JSON_NULL, JSON_FALSE, JSON_TRUE, JSON_NUMBER, JSON_STRING, JSON_LIST, JSON_OBJECT } kind;
    double number;
    char *text;
    char *name;                 /* inside an object */
    Json *first, *next;
};
Json *json_read(const char *path);
/* NULL when it is not there. */
const Json *json_find(const Json *object, const char *name);
const char *json_text(const Json *object, const char *name);
/* A number, or a text such as "0x00011000". */
uint32_t json_number(const Json *object, const char *name);

/* Frees what json_read made. */
void json_free(Json *json);

/* system.c ---------------------------------------------------------------- */

char *text_copy(const char *text);
char *text_format(const char *format, ...);
char *path_join(const char *folder, const char *name);
bool is_folder(const char *path);
bool is_file(const char *path);
int64_t file_length(const char *path);
bool make_folders(const char *path);
/* Sorted and ended by NULL; NULL when there is no such folder. */
char **folder_names(const char *path, size_t *count);
void free_names(char **names);
bool remove_tree(const char *path);
bool rename_path(const char *from, const char *to);
uint64_t free_space(const char *path);
struct SDL_Process;
/* Its standard output and errors come back through a pipe. */
struct SDL_Process *start_program(const char *const *arguments);
/* Waits for its end; NULL if it does not start. */
char *run_program(const char *const *arguments, int *code);
/* Where orig/ and gen/ are: the folder named, or FE_HOME, or the checkout. */
const char *home_folder(const char *given);
/* With slashes on every system. */
const char *program_path(void);
/* The folder with config/, runtime/ and the patched toolkit. */
const char *recomp_root(void);

/* disc.c ------------------------------------------------------------------ */

struct SDL_IOStream;

typedef struct {
    struct SDL_IOStream *file;
    uint64_t base;              /* of the game partition */
    uint32_t root_sector, root_size;
} Disc;

typedef struct {
    char *path;                 /* with slashes, from the top of the disc */
    uint32_t sector, size;
    bool folder;
} DiscFile;

typedef enum { DISC_OK, DISC_NO_FILE, DISC_NOT_A_DISC } DiscError;
typedef void (*DiscProgress)(uint64_t bytes, void *data);

/* Why the last call failed, for the launcher's page. */
extern char disc_problem[1024];
/* The last disc had a default.xbe of no version in config/. */
extern bool disc_unknown;
bool disc_readable(const char *path);
Disc *disc_open(const char *path, DiscError *error);
void disc_close(Disc *disc);
/* In the top folder, whatever the case of its letters. */
bool disc_find(Disc *disc, const char *name, DiscFile *found);
DiscFile *disc_files(Disc *disc, size_t *count);
uint8_t *disc_read(Disc *disc, const DiscFile *file);
bool disc_extract(Disc *disc, const DiscFile *file, const char *target, DiscProgress progress, void *data);
bool disc_unpack(Disc *disc, const char *folder, DiscProgress progress, void *data);
/* The name of the version in config/ whose default.xbe has this sha256, NULL if none has. */
const char *version_by_hash(const char *hash);
const char *disc_version(Disc *disc);
int disc_main(int argc, char **argv);

/* xbe.c ------------------------------------------------------------------- */

/* NULL where the toolkit has no name. */
extern const char *const kernel_names[];
extern const size_t kernel_name_count;
/* Writes the sections, libraries and kernel imports of the program as JSON. */
void xbe_analyse(const char *xbe, const char *target);
int parse_main(int argc, char **argv);

/* arrange.c --------------------------------------------------------------- */

void arrange(const char *source, const char *target, const char *version);
/* Every hook of the version, which the sorted code depends on. */
char *hook_summary(const char *version);
int arrange_main(int argc, char **argv);

/* compile.c --------------------------------------------------------------- */

typedef void (*CompileProgress)(size_t done, size_t total, void *data);
char *library_path(const char *home, const char *version);
char *find_clang(void);
/* Compiles what changed and links the library; how many files it compiled. */
size_t compile_library(const char *home, const char *version, int jobs, const char *optimisation,
                       CompileProgress progress, void *data);
int compile_main(int argc, char **argv);

/* prepare.c --------------------------------------------------------------- */

int prepare_main(int argc, char **argv);

/* image.c ----------------------------------------------------------------- */

typedef struct {
    char name[16];
    uint32_t address, size, file_at, file_size;
    bool executable, code;      /* code: not one of the sections that only hold data */
    /* As the game's loader maps it, with the zeros an instruction at the end may need. */
    const uint8_t *data;
    uint32_t length;
} Section;

typedef struct {
    uint32_t address;
    char *name;
} Import;

extern struct Image {
    const char *path;
    uint8_t *file;
    size_t file_size;
    uint32_t base, size, entry;
    Section sections[64];
    int section_count;
    Import *imports;
    int import_count;
} image;

void image_load(const char *path, const char *analysis);
static inline bool in_image(uint32_t address)
{
    return address - image.base < image.size;
}
const Section *section_at(uint32_t address);
/* From the file, NULL where it has no such bytes. */
const uint8_t *bytes_at(uint32_t address, uint32_t size);
bool word_at(uint32_t address, uint32_t *value);
const Import *import_at(uint32_t address);

/* decode.c ---------------------------------------------------------------- */

enum {
    CALL = 1 << 0, RETURN = 1 << 1, JUMP = 1 << 2, BRANCH = 1 << 3,     /* branch: only on a condition */
    HAS_TARGET = 1 << 4, HAS_MEMORY = 1 << 5, HAS_IMMEDIATE = 1 << 6, HAS_TABLE = 1 << 7,
    INT3 = 1 << 8, NOP = 1 << 9,
    STOPS = 1 << 10,            /* never goes on to the next one */
    NOT_GAME_CODE = 1 << 11,    /* interrupts, ports and the like */
    PUSH = 1 << 12, ENTER = 1 << 13, LEAVE = 1 << 14, ADD_ESP = 1 << 15, SUB_ESP = 1 << 16,
    PUSH_NUMBER = 1 << 17, MOV_EAX_NUMBER = 1 << 18, MOV_EBP_ESP = 1 << 19, LEA_EBP = 1 << 20,
    MOV_EDI_EDI = 1 << 21, MOV_CONSTANT = 1 << 22,
    LOADS_VTABLE = 1 << 23,     /* mov reg, [reg] */
    ADJUSTS_THIS = 1 << 24,
    BYTE_LOAD = 1 << 25,        /* widens a byte of a table */
    COMPARE = 1 << 26, ABOVE = 1 << 27, NOT_BELOW = 1 << 28,
};
enum { OPERAND_NONE, OPERAND_REGISTER, OPERAND_NUMBER, OPERAND_MEMORY };
/* Bits for `written`, `pushed` and `popped`. */
enum { EBX = 1 << 3, ESP = 1 << 4, EBP = 1 << 5, ESI = 1 << 6, EDI = 1 << 7 };

typedef struct {
    uint32_t address, flags;
    uint32_t target;            /* of a call, jump or branch that names it */
    uint32_t memory, immediate, table;
    uint32_t displacement;      /* of the first operand, or of a BYTE_LOAD's second */
    uint32_t text;
    uint16_t written;           /* eax, ecx, edx, ebx and so on, then ax and so on */
    uint8_t size;
    uint8_t operand, reg, base, index, scale, segment;  /* the first operand, Capstone's numbers */
    uint8_t pushed, popped;
    uint8_t flags_read, flags_written;
} Insn;

void decode_start(void);
/* The instruction that starts here, NULL if none does. Each is decoded only once. */
const Insn *decode(uint32_t address);
const char *insn_name(const Insn *insn);
const char *insn_operands(const Insn *insn);

/* What is known about single addresses. */
enum {
    FUNCTION = 1 << 0, ALIAS = 1 << 1, CANDIDATE = 1 << 2,
    CLAIMED = 1 << 3,           /* code of a callback that was recovered */
    TAIL = 1 << 4, PROVEN = 1 << 5, TAKEN = 1 << 6, REACHED = 1 << 7,
    TABLE_REF = 1 << 8,         /* some jump names it as its table */
    TABLE_START = 1 << 9, BYTE_TABLE = 1 << 10, ARM = 1 << 11, NEVER = 1 << 12,
};
extern uint16_t *marks;
static inline bool marked(uint32_t address, unsigned mask)
{
    return in_image(address) && (marks[address - image.base] & mask);
}
static inline void mark(uint32_t address, unsigned mask)
{
    if (in_image(address))
        marks[address - image.base] |= (uint16_t)mask;
}
void unmark_all(unsigned mask);

/* The listing: one stream of instructions for each stretch of code, in the order they were
 * found. Removed ones stay in `listing` as REMOVED. */
#define REMOVED 0xFFFFFFFFu
extern List listing;
extern size_t instruction_count;
const Insn *instruction(uint32_t address);
/* The one whose bytes hold `address` without starting there. */
const Insn *instruction_over(uint32_t address);
int instructions_between(uint32_t start, uint32_t end);

size_t sweep(const Section *section);
/* Decodes from here until it meets the listing again; how many were new. */
int decode_from(uint32_t address, bool replace);
int skip_jump_tables(void);

extern Map table_ends;          /* a jump table's start and end */
/* The words of a measured table: how many, and where the first one is. */
int table_entries(uint32_t table, uint32_t *first);
/* Bytes of the index table at `table` by the check in front of it, -1 if there is none. */
int64_t index_table_length(uint32_t table);

/* Everything control flow reaches from the entries, between two addresses, or in all
 * sections with code when both are 0. */
void reach(const uint32_t *entries, size_t count, uint32_t low, uint32_t high, List *out);

/* Looks at code without adding it to the listing ------------------------- */

typedef enum { INDIRECT_NEVER, INDIRECT_ANY, INDIRECT_MEMORY } Indirect;
typedef struct {
    uint32_t tails;             /* marks of addresses a jump may leave to */
    bool entry_frame;           /* it has to save what it restores */
    Indirect indirect;          /* which indirect jumps may leave */
    List *escapes;              /* takes jumps to addresses nobody has proven, instead of refusing */
} Closing;
/* Is everything from `address` on closed: each path returns, leaves as allowed or loops,
 * and stays between the two bounds? */
bool is_closed_body(uint32_t address, uint32_t lower, uint32_t upper, const Closing *how);
bool is_returning_body(uint32_t address, int most);
/* Where the straight code here ends in a jump out; false for any other end. */
bool tail_call_of(uint32_t address, uint32_t *target);
bool block_tail_jump(uint32_t address, uint32_t most, uint32_t *target);
bool is_vcall_thunk(uint32_t address);
bool is_prologue(uint32_t address);
bool is_constant_stub(uint32_t address);
bool is_function_body(uint32_t address);

/* functions.c ------------------------------------------------------------- */

typedef struct {
    uint32_t start, end;
    const Section *section;
    const char *name;
    int method;
    int instructions;
    bool prologue;
    List calls, callers;
} Function;
extern Function *functions;
extern size_t function_count;
const char *method_name(int method);
const char *method_confidence(int method);

typedef struct {
    uint32_t address;
    char *name;
    const char *kind, *section, *confidence;
} Label;
extern Label *labels;
extern size_t label_count;
const Label *label_at(uint32_t address);

typedef struct {
    uint32_t address, length;
} Text;
extern Text *texts;
extern size_t text_count;

typedef struct {
    uint32_t address;
    bool observed;              /* a run was seen going there */
} Seed;

void labels_start(void);
/* Finds all functions, with the seeds as certain starts. */
void functions_find(const Seed *seeds, size_t count);

/* disasm.c ---------------------------------------------------------------- */

int disasm_main(int argc, char **argv);

#endif
