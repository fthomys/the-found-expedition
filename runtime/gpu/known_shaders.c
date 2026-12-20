#include "known_shaders.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "hash.h"
#include "shader_compiler.h"
#include "timing.h"
#include "wide.h"

enum { VERTEX_PLACES = 1024, PIXEL_PLACES = 2048, PIPELINE_PLACES = 16384 };
enum { MOST_THREADS = 4, STACK = 4 << 20, MOST_BYTES = 2 << 20 };

/* A place in one of the tables; a hash of 0 is a free one. */
typedef struct {
    uint64_t hash;
    int ready;
    union {
        VertexShader vertex;
        SDL_GPUShader *pixel;
        SDL_GPUGraphicsPipeline *pipeline;
    } made;
} Known;

typedef struct { Known *places; uint32_t size, count; } Table;

static Known vertex_places[VERTEX_PLACES], pixel_places[PIXEL_PLACES], pipeline_places[PIPELINE_PLACES];
static Table vertices = { vertex_places, VERTEX_PLACES, 0 }, pixels = { pixel_places, PIXEL_PLACES, 0 },
             pipelines = { pipeline_places, PIPELINE_PLACES, 0 };
static SDL_GPUDevice *device;
static SDL_Mutex *lock;
static SDL_Condition *changed;

/* The file -------------------------------------------------------------- */

typedef enum { RECORD_VERTEX, RECORD_PIXEL, RECORD_PIPELINE, RECORDS } RecordKind;

typedef struct { char name[8]; uint32_t pixel_bytes, pipeline_bytes; } Header;
typedef struct { uint32_t kind, bytes; } Record;
typedef struct { uint32_t flat, program[VERTEX_PROGRAM_SLOTS][4]; } VertexRecord;
typedef struct { uint64_t vertex, pixel; PipelineState state; } PipelineRecord;    /* without its shaders */

static const Header header = { "FESHADE1", sizeof(PixelState), sizeof(PipelineState) };
static FILE *file;

/* Called with the lock held. */
static void keep(RecordKind kind, const void *data, size_t bytes)
{
    const Record record = { kind, (uint32_t)bytes };

    if (!file)
        return;
    fwrite(&record, sizeof record, 1, file);
    fwrite(data, bytes, 1, file);
    fflush(file);
}

/* Finding and making ------------------------------------------------------ */

/* The place of a hash, which is free when it is not there. Called with the lock held. */
static Known *place_of(const Table *table, uint64_t hash)
{
    uint32_t at = (uint32_t)(hash >> 8) % table->size;

    while (table->places[at].hash && table->places[at].hash != hash)
        at = (at + 1) % table->size;
    return &table->places[at];
}

/* 1 when the caller has to make it and say so with finish(); else it is there. */
static int begin(Table *table, uint64_t hash, Known **known)
{
    int mine;

    SDL_LockMutex(lock);
    *known = place_of(table, hash);
    mine = !(*known)->hash;
    if (mine) {
        if (++table->count >= table->size) {
            fprintf(stderr, "[GPU] more than %u different shaders or pipelines\n", table->size);
            abort();
        }
        (*known)->hash = hash;
    }
    while (!mine && !(*known)->ready)
        SDL_WaitCondition(changed, lock);
    SDL_UnlockMutex(lock);
    return mine;
}

static void finish(Known *known, int keep_it, RecordKind kind, const void *data, size_t bytes)
{
    SDL_LockMutex(lock);
    known->ready = 1;
    if (keep_it)
        keep(kind, data, bytes);
    SDL_BroadcastCondition(changed);
    SDL_UnlockMutex(lock);
}

static Known *make_vertex(const uint32_t (*program)[4], uint32_t start, uint32_t length, int flat, int keep_it)
{
    const uint64_t hash = hash_bytes(program[start], 16ull * length, (uint64_t)flat) | 1;
    Text source = { 0 };
    VertexRecord record;
    Known *known;

    if (!begin(&vertices, hash, &known))
        return known;
    vertex_shader_write(&source, program, start, flat);
    known->made.vertex = (VertexShader){
        shader_compile(device, SDL_GPU_SHADERSTAGE_VERTEX, source.start, 0, 2),
        vertex_program_inputs(program, start), wide_is_flat(program, start)
    };
    text_free(&source);
    record.flat = (uint32_t)flat;
    memcpy(record.program, program[start], 16ull * length);
    finish(known, keep_it, RECORD_VERTEX, &record, sizeof record.flat + 16ull * length);
    return known;
}

static Known *make_pixel(const PixelState *state, int keep_it)
{
    uint32_t samplers = 0;
    Text source = { 0 };
    Known *known;

    if (!begin(&pixels, hash_bytes(state, sizeof *state, 0) | 1, &known))
        return known;
    for (int i = 0; i < 4; i++)
        samplers += (uint32_t)pixel_stage_samples(state->stage_program, i);
    pixel_shader_write(&source, state);
    known->made.pixel = shader_compile(device, SDL_GPU_SHADERSTAGE_FRAGMENT, source.start, samplers, 1);
    text_free(&source);
    finish(known, keep_it, RECORD_PIXEL, state, sizeof *state);
    return known;
}

/* The hash behind a shader of the tables, 0 for one of the renderer's own. */
static uint64_t hash_of(const Table *table, const SDL_GPUShader *shader)
{
    for (uint32_t i = 0; i < table->size; i++) {
        const Known *known = &table->places[i];

        if (known->ready && (table == &vertices ? known->made.vertex.shader : known->made.pixel) == shader)
            return known->hash;
    }
    return 0;
}

static Known *make_pipeline(const PipelineState *state, int keep_it)
{
    PipelineRecord record;
    Known *known;

    if (!begin(&pipelines, hash_bytes(state, sizeof *state, 0) | 1, &known))
        return known;
    known->made.pipeline = pipeline_create(device, state);
    memset(&record, 0, sizeof record);
    memcpy(&record.state, state, sizeof *state);
    if (keep_it) {
        SDL_LockMutex(lock);
        record.vertex = hash_of(&vertices, state->vertex);
        record.pixel = hash_of(&pixels, state->pixel);
        SDL_UnlockMutex(lock);
    }
    record.state.vertex = record.state.pixel = NULL;
    finish(known, record.vertex && record.pixel, RECORD_PIPELINE, &record, sizeof record);
    return known;
}

/* For the renderer ------------------------------------------------------- */

/* Only what took time counts as made: most are there already. */
static void count(TimeOf what, uint64_t start)
{
    if (timing_start() - start > 50000)
        timing_end(what, start);
}

const VertexShader *known_vertex(const uint32_t (*program)[4], uint32_t start, uint32_t length, int flat)
{
    const uint64_t since = timing_start();
    const Known *known = make_vertex(program, start, length, flat, 1);

    count(TIME_SHADERS, since);
    return &known->made.vertex;
}

SDL_GPUShader *known_pixel(const PixelState *state)
{
    const uint64_t since = timing_start();
    const Known *known = make_pixel(state, 1);

    count(TIME_SHADERS, since);
    return known->made.pixel;
}

SDL_GPUGraphicsPipeline *known_pipeline(const PipelineState *state)
{
    const uint64_t since = timing_start();
    const Known *known = make_pipeline(state, 1);

    count(TIME_PIPELINES, since);
    return known->made.pipeline;
}

/* Ahead of the game ------------------------------------------------------ */

typedef struct {
    RecordKind kind;
    const uint8_t *data;
    uint32_t length;            /* instructions of a vertex program */
    uint32_t flat;
} Job;

/* Shaders come first, as the pipelines need them. */
static struct {
    Job *jobs;
    int count, shaders;
    SDL_AtomicInt next, shaders_done, done;
    uint64_t start;
} ahead;

static void add_job(Job job)
{
    static int room;

    if (ahead.count == room) {
        room = room ? 2 * room : 256;
        ahead.jobs = SDL_realloc(ahead.jobs, (size_t)room * sizeof *ahead.jobs);
        if (!ahead.jobs) {
            fprintf(stderr, "[GPU] out of memory for the known shaders\n");
            abort();
        }
    }
    ahead.jobs[ahead.count++] = job;
}

/* What an earlier start wrote, as far as it is whole. Returns how many bytes of it are. */
static size_t read_records(const uint8_t *data, size_t size, int shaders)
{
    size_t at = sizeof header;

    while (at + sizeof(Record) <= size) {
        const uint8_t *body = data + at + sizeof(Record);
        Record record;

        memcpy(&record, data + at, sizeof record);
        if (record.kind >= RECORDS || record.bytes > size - at - sizeof record
            || (record.kind == RECORD_PIXEL && record.bytes != sizeof(PixelState))
            || (record.kind == RECORD_PIPELINE && record.bytes != sizeof(PipelineRecord))
            || (record.kind == RECORD_VERTEX && (record.bytes < 20 || record.bytes > sizeof(VertexRecord)
                                                 || record.bytes % 16 != 4)))
            break;
        if (shaders && record.kind == RECORD_VERTEX)
            add_job((Job){ RECORD_VERTEX, body + 4, record.bytes / 16, body[0] });
        else if (shaders == (record.kind != RECORD_PIPELINE))
            add_job((Job){ (RecordKind)record.kind, body, 0, 0 });
        at += sizeof record + record.bytes;
    }
    return at;
}

static void open_file(const char *folder)
{
    char path[1100];
    size_t size = 0, whole = 0;
    uint8_t *data;              /* stays, the jobs point into it */

    SDL_snprintf(path, sizeof path, "%s/shaders.bin", folder);
    data = SDL_LoadFile(path, &size);
    if (data && size >= sizeof header && size <= MOST_BYTES && !memcmp(data, &header, sizeof header)) {
        whole = read_records(data, size, 1);
        ahead.shaders = ahead.count;
        read_records(data, size, 0);
    }
    /* One that was cut off, or is from another version, starts again with what is good. */
    file = fopen(path, whole && whole == size ? "ab" : "wb");
    if (!file)
        fprintf(stderr, "[GPU] cannot write %s\n", path);
    else if (!whole)
        fwrite(&header, sizeof header, 1, file);
    else if (whole != size)
        fwrite(data, whole, 1, file);
    if (file)
        fflush(file);
}

static const Known *ready_one(const Table *table, uint64_t hash)
{
    const Known *known;

    SDL_LockMutex(lock);
    known = place_of(table, hash);
    if (!known->hash || !known->ready)
        known = NULL;
    SDL_UnlockMutex(lock);
    return known;
}

static void work_on(const Job *job)
{
    if (job->kind == RECORD_VERTEX) {
        uint32_t program[VERTEX_PROGRAM_SLOTS][4] = { 0 };

        memcpy(program, job->data, 16ull * job->length);
        if (vertex_program_length((const uint32_t (*)[4])program, 0) == job->length)
            make_vertex((const uint32_t (*)[4])program, 0, job->length, (int)job->flat, 0);
    } else if (job->kind == RECORD_PIXEL) {
        PixelState state;

        memcpy(&state, job->data, sizeof state);
        make_pixel(&state, 0);
    } else {
        const Known *vertex, *pixel;
        PipelineRecord record;

        memcpy(&record, job->data, sizeof record);
        vertex = ready_one(&vertices, record.vertex);
        pixel = ready_one(&pixels, record.pixel);
        if (!vertex || !pixel || !vertex->made.vertex.shader || !pixel->made.pixel)
            return;
        record.state.vertex = vertex->made.vertex.shader;
        record.state.pixel = pixel->made.pixel;
        make_pipeline(&record.state, 0);
    }
}

static int SDLCALL worker(void *unused)
{
    int number;

    (void)unused;
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    while ((number = SDL_AddAtomicInt(&ahead.next, 1)) < ahead.count) {
        if (number >= ahead.shaders) {
            SDL_LockMutex(lock);
            while (SDL_GetAtomicInt(&ahead.shaders_done) < ahead.shaders)
                SDL_WaitCondition(changed, lock);
            SDL_UnlockMutex(lock);
        }
        work_on(&ahead.jobs[number]);
        if (number < ahead.shaders) {
            SDL_LockMutex(lock);
            SDL_AddAtomicInt(&ahead.shaders_done, 1);
            SDL_BroadcastCondition(changed);
            SDL_UnlockMutex(lock);
        }
        if (SDL_AddAtomicInt(&ahead.done, 1) == ahead.count - 1)
            fprintf(stderr, "[GPU] %d shaders and %d pipelines made ahead in %.0f ms\n", ahead.shaders,
                    ahead.count - ahead.shaders, (double)(SDL_GetTicksNS() - ahead.start) / 1e6);
    }
    return 0;
}

void known_start(SDL_GPUDevice *gpu)
{
    device = gpu;
    lock = SDL_CreateMutex();
    changed = SDL_CreateCondition();
    shader_compiler_start();
}

void known_prepare(const char *folder)
{
    const SDL_PropertiesID properties = SDL_CreateProperties();
    const int threads = SDL_clamp(SDL_GetNumLogicalCPUCores() / 4, 1, MOST_THREADS);

    ahead.start = SDL_GetTicksNS();
    open_file(folder);
    SDL_SetPointerProperty(properties, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, (void *)worker);
    SDL_SetStringProperty(properties, SDL_PROP_THREAD_CREATE_NAME_STRING, "shaders");
    SDL_SetNumberProperty(properties, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, STACK);
    for (int i = 0; i < threads && i < ahead.count; i++) {
        SDL_Thread *thread = SDL_CreateThreadWithProperties(properties);

        if (!thread)
            fprintf(stderr, "[GPU] no thread to make shaders: %s\n", SDL_GetError());
        SDL_DetachThread(thread);
    }
    SDL_DestroyProperties(properties);
}
