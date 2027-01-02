// Load-time accelerator for Feral's Intel build of XCOM 2: War of the Chosen (macOS 1.3.2).
//
// Inserted with DYLD_INSERT_LIBRARIES into an isolated copy. It never edits code. It swaps entries in
// tables of function pointers, and only after the executable's UUID and every original entry match.
// The X2A variable picks parts: alloc, find, loc, read, text, wait, overlap, metal, menu, trace, shaders,
// passes, prefetch. Any other value only records timings. X2A_FPS holds the frame rate to an even pace and needs the metal part.
#include <ctype.h>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <malloc/malloc.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/ucontext.h>
#include <time.h>
#include <unistd.h>
#include "accel.h"
#include "mimalloc.h"

static uintptr_t base;  // runtime address of image offset 0
static int log_fd = -1;
static char dir[1024];
static uint64_t t0, pause_ticks;

static uint64_t now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }

static void note(const char *format, ...) {
    if (log_fd < 0) return;
    char line[2048];
    int n = snprintf(line, sizeof line, "[%8.2f] ", (double)(now() - t0) / 1e9);
    va_list args;
    va_start(args, format);
    n += vsnprintf(line + n, sizeof line - (size_t)n - 1, format, args);
    va_end(args);
    if (n > (int)sizeof line - 2) n = sizeof line - 2;
    line[n++] = '\n';
    write(log_fd, line, (size_t)n);
}

#define AT(type, offset) ((type)(base + (offset)))

static bool swap(uintptr_t slot, uintptr_t expected, void *replacement) {
    uintptr_t *entry = AT(uintptr_t *, slot);
    if (*entry != base + expected) {
        note("SKIP slot %#lx: unexpected entry", (unsigned long)slot);
        return false;
    }
    *entry = (uintptr_t)replacement;
    return true;
}

// ---------------------------------------------------------------- alloc
// The engine asks for at least 32-byte alignment on every allocation, so each one takes the system
// allocator's slow aligned path, and every resize is allocate + copy + free.
#define V_MALLOC 0x33020d0
#define V_REALLOC 0x33020d8
#define V_FREE 0x33020e0

typedef void *(*engine_realloc_fn)(void *, void *, uint32_t, uint32_t);
typedef void (*engine_free_fn)(void *, void *);
static engine_free_fn free_orig;
static _Atomic uint64_t n_malloc, n_realloc, n_foreign;

static bool ours(const void *p) { return mi_is_in_heap_region(p); }

static void *hook_malloc(void *self, uint32_t size, uint32_t align) {
    (void)self;
    atomic_fetch_add_explicit(&n_malloc, 1, memory_order_relaxed);
    return x2a_alloc(size, align);
}

static void hook_free(void *self, void *p) {
    if (!p) return;
    if (ours(p)) mi_free(p);
    else {
        atomic_fetch_add_explicit(&n_foreign, 1, memory_order_relaxed);
        free_orig(self, p);
    }
}

static void *hook_realloc(void *self, void *p, uint32_t size, uint32_t align) {
    atomic_fetch_add_explicit(&n_realloc, 1, memory_order_relaxed);
    if (!p) return x2a_alloc(size, align);
    if (!size) {
        hook_free(self, p);
        return NULL;
    }
    if (ours(p)) return x2a_resize(p, size, align);
    void *fresh = x2a_alloc(size, align);
    if (fresh) {
        size_t old = malloc_size(p);
        memcpy(fresh, p, old < size ? old : size);
    }
    hook_free(self, p);
    return fresh;
}

// ---------------------------------------------------------------- shared file manager entries
#define V_FINDFILES 0x30c3610
#define V_FILESIZE 0x30c3670
#define V_DEFAULT_PATH 0xb0  // both return an FString through a hidden first argument
#define V_USER_PATH 0xb8

typedef void *(*path_fn)(FString *, void *, const uint16_t *);
typedef void (*findfiles_fn)(void *, FStringArray *, const uint16_t *, int, int);
typedef int (*filesize_fn)(void *, const uint16_t *);
static findfiles_fn findfiles_orig;
static filesize_fn filesize_orig;

static void *engine_realloc(void *p, uint32_t size) {
    return AT(void *(*)(void *, uint32_t, uint32_t), 0x11dcf10)(p, size, 8);
}
static void engine_free(void *p) { AT(void (*)(void *), 0x11d3d60)(p); }

// ---------------------------------------------------------------- find
// Mod folders are listed several times during startup, and each listing walks the folder separately
// for files and for subfolders. Walk each folder once and answer the rest from memory.
static pthread_mutex_t find_lock = PTHREAD_MUTEX_INITIALIZER;
static x2a_table listings;
static _Atomic uint64_t find_hits, find_walks, find_other, find_ns;

static bool walk(const uint16_t *path, x2a_listing *out) {
    _Alignas(16) uint8_t data[1024];
    intptr_t h = AT(intptr_t (*)(const uint16_t *, void *), 0x1961d80)(path, data);
    if (h == -1) return true;
    bool ok = true;
    do {
        uint32_t attributes;
        memcpy(&attributes, data, 4);
        ok = x2a_listing_add(out, (const uint16_t *)(data + 0x2c), (attributes & 0x10) != 0) && ok;
    } while (AT(int (*)(intptr_t, void *), 0x1962850)(h, data));
    AT(void (*)(intptr_t), 0x1962910)(h);
    return ok;
}

static void hook_findfiles(void *self, FStringArray *out, const uint16_t *pattern, int files, int dirs) {
    static const uint16_t none[1];
    if (!pattern || out->num || !x2a_is_mod_path(pattern)) {
        atomic_fetch_add_explicit(&find_other, 1, memory_order_relaxed);
        findfiles_orig(self, out, pattern, files, dirs);
        return;
    }
    uint64_t start = now();
    pthread_mutex_lock(&find_lock);
    x2a_listing *l = x2a_table_get(&listings, pattern);
    pthread_mutex_unlock(&find_lock);
    if (l) atomic_fetch_add_explicit(&find_hits, 1, memory_order_relaxed);
    else {
        // Same order as the original: the user's copy of the folder first, then the installed one.
        uintptr_t *v = *(uintptr_t **)self;
        FString def = {0}, user = {0};
        x2a_listing fresh = {0};
        ((path_fn)v[V_DEFAULT_PATH / 8])(&def, self, pattern);
        ((path_fn)v[V_USER_PATH / 8])(&user, self, def.num ? def.data : none);
        bool ok = walk(user.num ? user.data : none, &fresh);
        fresh.split = fresh.count;
        ok = walk(def.num ? def.data : none, &fresh) && ok;
        engine_free(user.data);
        engine_free(def.data);
        atomic_fetch_add_explicit(&find_walks, 1, memory_order_relaxed);
        if (!ok) {
            x2a_listing_clear(&fresh);
            findfiles_orig(self, out, pattern, files, dirs);
            return;
        }
        pthread_mutex_lock(&find_lock);
        l = x2a_table_put(&listings, pattern, &fresh);
        pthread_mutex_unlock(&find_lock);
        if (!l) {
            findfiles_orig(self, out, pattern, files, dirs);
            return;
        }
    }
    x2a_listing_emit(l, out, files, dirs, engine_realloc);
    atomic_fetch_add_explicit(&find_ns, now() - start, memory_order_relaxed);
}

// ---------------------------------------------------------------- loc
// Each text lookup probes every mod for a localisation file, and most mods have none. The engine
// remembers files it found but not files it missed. Remember the misses.
static pthread_mutex_t loc_lock = PTHREAD_MUTEX_INITIALIZER;
static x2a_table misses;
static _Atomic uint64_t loc_hits, loc_misses;

static int hook_filesize(void *self, const uint16_t *path) {
    if (!path || !x2a_is_localization(path)) return filesize_orig(self, path);
    pthread_mutex_lock(&loc_lock);
    bool missing = x2a_table_get(&misses, path) != NULL;
    pthread_mutex_unlock(&loc_lock);
    if (missing) {
        atomic_fetch_add_explicit(&loc_hits, 1, memory_order_relaxed);
        return -1;
    }
    int size = filesize_orig(self, path);
    if (size == -1) {
        x2a_listing empty = {0};
        pthread_mutex_lock(&loc_lock);
        x2a_table_put(&misses, path, &empty);
        pthread_mutex_unlock(&loc_lock);
        atomic_fetch_add_explicit(&loc_misses, 1, memory_order_relaxed);
    }
    return size;
}

// ---------------------------------------------------------------- read
// Uncompressed packages arrive in 32 KB requests that each round trip to a file thread while the game
// thread spins, and the C library fills each one in 4 KB pieces. Ask for more, and read it directly.
#define V_PRECACHE 0x3231898
#define READ_AHEAD (256 * 1024)
typedef int (*precache_fn)(uint8_t *, int, int);
static precache_fn precache_orig;
static _Atomic uint64_t precache_grown, direct_reads, direct_bytes, read_ns;

static int hook_precache(uint8_t *ar, int offset, int count) {
    int32_t size = *(int32_t *)(ar + 0xa0), from = *(int32_t *)(ar + 0xac), to = *(int32_t *)(ar + 0xb4);
    void *chunks = *(void **)(ar + 0xd8);
    int want = x2a_grow_read(offset, count, size, from, to, chunks != NULL, READ_AHEAD);
    if (want != count) atomic_fetch_add_explicit(&precache_grown, 1, memory_order_relaxed);
    return precache_orig(ar, offset, want);
}

// ---- prefetch. The game waits for the disk during much of a load, and it reads mostly the same data every time.
// Write down what this run read. If X2A_READS names such a list, read it ahead, so macOS already holds it in memory.
#define READERS 3
#define AT_ONCE 4  // megabytes
static bool prefetch;
static pthread_mutex_t reads_lock = PTHREAD_MUTEX_INITIALIZER;
static x2a_reads done_reads, wanted;
static _Atomic uint32_t next_wanted, readers_left;
static _Atomic uint64_t prefetched;
static uint32_t most_ahead;

static void remember_read(int fd, uint64_t size) {
    char path[1024];
    off_t end = lseek(fd, 0, SEEK_CUR);
    if (end < (off_t)size || fcntl(fd, F_GETPATH, path) == -1) return;
    pthread_mutex_lock(&reads_lock);
    x2a_reads_add(&done_reads, path, (uint64_t)end - size, size);
    pthread_mutex_unlock(&reads_lock);
}

static uint32_t megabytes_used(void) {
    pthread_mutex_lock(&reads_lock);
    uint32_t n = done_reads.count;
    pthread_mutex_unlock(&reads_lock);
    return n;
}

static void write_reads(void) {
    static uint32_t written;
    static int fd = -1;
    char line[1200];
    if (fd < 0) {
        snprintf(line, sizeof line, "%s/reads.txt", dir);
        if ((fd = open(line, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600)) < 0) return;
    }
    pthread_mutex_lock(&reads_lock);
    while (written < done_reads.count) {
        uint32_t n = x2a_reads_run(&done_reads, written, UINT32_MAX);
        x2a_need need = done_reads.needs[written];
        int length = snprintf(line, sizeof line, "%u %u %s\n", need.block, n, done_reads.files[need.file].path);
        if (length < (int)sizeof line) write(fd, line, (size_t)length);
        written += n;
    }
    pthread_mutex_unlock(&reads_lock);
}

static void *read_ahead(void *unused) {
    (void)unused;
    char *buffer = malloc(AT_ONCE * (size_t)X2A_BLOCK);
    int fd = -1;
    uint32_t open_file = UINT32_MAX;
    for (uint32_t i; buffer && (i = atomic_fetch_add(&next_wanted, AT_ONCE)) < wanted.count;) {
        uint32_t end = i + AT_ONCE < wanted.count ? i + AT_ONCE : wanted.count;
        while (i > megabytes_used() + most_ahead) usleep(100000);
        while (i < end) {
            uint32_t n = x2a_reads_run(&wanted, i, end - i);
            x2a_need need = wanted.needs[i];
            if (need.file != open_file) {
                if (fd >= 0) close(fd);
                fd = open(wanted.files[need.file].path, O_RDONLY | O_CLOEXEC);
                open_file = need.file;
            }
            ssize_t got = fd < 0 ? 0 : pread(fd, buffer, n * (size_t)X2A_BLOCK, (off_t)need.block * X2A_BLOCK);
            if (got > 0) atomic_fetch_add_explicit(&prefetched, (uint64_t)got, memory_order_relaxed);
            i += n;
        }
    }
    if (fd >= 0) close(fd);
    free(buffer);
    if (atomic_fetch_sub(&readers_left, 1) == 1) note("PREFETCH done, %llu MB", (unsigned long long)atomic_load(&prefetched) >> 20);
    return NULL;
}

static void start_prefetch(void) {
    const char *list = getenv("X2A_READS");
    FILE *f = list ? fopen(list, "r") : NULL;
    uint64_t memory = 0;
    size_t length = sizeof memory;
    sysctlbyname("hw.memsize", &memory, &length, NULL, 0);
    prefetch = true;
    if (f) {
        char line[1200], path[1100];
        unsigned block, count;
        while (fgets(line, sizeof line, f))
            if (sscanf(line, "%u %u %1099[^\n]", &block, &count, path) == 3) x2a_reads_add(&wanted, path, (uint64_t)block * X2A_BLOCK, (uint64_t)count * X2A_BLOCK);
        fclose(f);
    }
    // Stay at most a third of memory ahead of the game. More would push out what it needs next.
    most_ahead = (uint32_t)(memory / 3 / X2A_BLOCK);
    note("prefetch on, %u MB listed, at most %u MB ahead", wanted.count, most_ahead);
    if (!wanted.count) return;
    atomic_store(&readers_left, READERS);
    for (int i = 0; i < READERS; i++) {
        pthread_t t;
        if (!pthread_create(&t, NULL, read_ahead, NULL)) pthread_detach(t);
        else atomic_fetch_sub(&readers_left, 1);
    }
}

static size_t import_fread(void *into, size_t size, size_t count, FILE *f) {
    uint64_t start = now(), got = 0;
    size_t n = x2a_fread(into, size, count, f, &got);
    if (got) {
        atomic_fetch_add_explicit(&direct_reads, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&direct_bytes, got, memory_order_relaxed);
        if (prefetch) remember_read(fileno(f), got);
    }
    atomic_fetch_add_explicit(&read_ns, now() - start, memory_order_relaxed);
    return n;
}

// ---------------------------------------------------------------- text and wait
static _Atomic uint64_t pauses;

static int import_tolower(int c) { return x2a_fold(c, __tolower); }

// The game thread yields in a tight loop while the file thread fills its buffer. Only that loop pauses.
static int import_yield(void) {
    static _Thread_local x2a_spin spin;
    if ((uintptr_t)__builtin_return_address(0) == base + 0x11eb86e && x2a_should_pause(&spin, now())) {
        atomic_fetch_add_explicit(&pauses, 1, memory_order_relaxed);
        mach_wait_until(mach_absolute_time() + pause_ticks);
    }
    return sched_yield();
}

// ---------------------------------------------------------------- overlap
// The engine waits for the graphics chip twice a frame: once after presenting, and once for last frame's visibility
// tests. So the two take turns instead of working at the same time. Unreal already handles this for several graphics
// chips drawing alternate frames: told there are two, it skips the first wait and reads visibility from two frames
// ago. The rest of that mode stays off, because it has a switch of its own. Reading the older tests still stops the
// game from running further ahead than that.
#define V_GPU_COUNT 0x32ffb68

// ---------------------------------------------------------------- metal
// When a shader pipeline fails to build, Feral's renderer ignores the error and draws anyway, which
// crashes the driver. Skip those draws, and record what failed.
#define V_ENCODER 0x3289870
#define S_PIPELINE 0x32eb418
#define S_LIBRARY 0x32eb510
#define S_DRAWABLE 0x32eb430
#define S_PRESENT 0x32eb088
typedef uint64_t (*call_fn)(void *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
#define DRAWS 12
static const uint16_t draw_slot[DRAWS] = {0x158, 0x160, 0x168, 0x170, 0x178, 0x180, 0x188, 0x190, 0x1c0, 0x1c8, 0x1d0, 0x1d8};
static const uint32_t draw_code[DRAWS] = {0x18f5920, 0x18f5950, 0x18f5980, 0x18f59c0, 0x18f5a00, 0x18f5a40,
                                          0x18f5a80, 0x18f5ab0, 0x18f5bc0, 0x18f5c00, 0x18f5c40, 0x18f5c80};
static call_fn draw_orig[DRAWS], set_pipeline_orig, begin_orig;
static struct { _Atomic(void *) encoder; _Atomic bool ready; } encoders[256];
static _Atomic uint64_t skipped, draws, pipelines, pipeline_ns, pipelines_failed, libraries, library_ns, libraries_failed;

static _Atomic bool *ready(void *encoder) {
    size_t i = ((uintptr_t)encoder >> 4) * 2654435761u % 256;
    for (int step = 0; step < 256; step++, i = (i + 1) % 256) {
        void *seen = atomic_load(&encoders[i].encoder);
        if (!seen && atomic_compare_exchange_strong(&encoders[i].encoder, &seen, encoder)) return &encoders[i].ready;
        if (seen == encoder) return &encoders[i].ready;
    }
    return NULL;
}

static uint64_t hook_begin(void *e, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t f, uint64_t g, uint64_t h, uint64_t i, uint64_t j, uint64_t k) {
    _Atomic bool *r = ready(e);
    if (r) atomic_store(r, false);
    return begin_orig(e, a, b, c, d, f, g, h, i, j, k);
}

static uint64_t hook_set_pipeline(void *e, uint64_t state, uint64_t b, uint64_t c, uint64_t d, uint64_t f, uint64_t g, uint64_t h, uint64_t i, uint64_t j, uint64_t k) {
    _Atomic bool *r = ready(e);
    if (r) atomic_store(r, state != 0);
    return state ? set_pipeline_orig(e, state, b, c, d, f, g, h, i, j, k) : 0;
}

static uint64_t draw(int which, void *e, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t f, uint64_t g, uint64_t h, uint64_t i, uint64_t j, uint64_t k) {
    _Atomic bool *r = ready(e);
    if (r && !atomic_load(r)) {
        atomic_fetch_add_explicit(&skipped, 1, memory_order_relaxed);
        return 0;
    }
    atomic_fetch_add_explicit(&draws, 1, memory_order_relaxed);
    return draw_orig[which](e, a, b, c, d, f, g, h, i, j, k);
}
#define DRAW(n) \
    static uint64_t draw##n(void *e, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t f, uint64_t g, uint64_t h, uint64_t i, uint64_t j, uint64_t k) { \
        return draw(n, e, a, b, c, d, f, g, h, i, j, k); \
    }
DRAW(0) DRAW(1) DRAW(2) DRAW(3) DRAW(4) DRAW(5) DRAW(6) DRAW(7) DRAW(8) DRAW(9) DRAW(10) DRAW(11)
static const call_fn draw_hook[DRAWS] = {draw0, draw1, draw2, draw3, draw4, draw5, draw6, draw7, draw8, draw9, draw10, draw11};

typedef void *id;
typedef void *SEL;
static SEL (*sel)(const char *);
static void *msg;
static id (*get_class)(const char *);
static void *(*pool_push)(void);
static void (*pool_pop)(void *);
#define SEND(ret, ...) ((ret (*)(id, SEL, ##__VA_ARGS__))msg)

static const char *text(id object) {
    if (!object) return "(none)";
    id s = SEND(id)(object, sel("description"));
    const char *u = s ? SEND(const char *)(s, sel("UTF8String")) : NULL;
    return u ? u : "(none)";
}
static const char *function_name(id descriptor, const char *which) {
    id f = SEND(id)(descriptor, sel(which));
    return f ? text(SEND(id)(f, sel("name"))) : "(missing)";
}

static void save_text(const char *kind, uint64_t number, const char *body) {
    char path[1200];
    snprintf(path, sizeof path, "%s/%s-%04llu.txt", dir, kind, (unsigned long long)number);
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return;
    write(fd, body, strlen(body));
    close(fd);
}

// Shader sources, kept so that a rejected pipeline can be repaired or reported.
static _Atomic(id) sources[4096];

static const char *source_of(const char *function) {
    for (size_t i = 0; i < sizeof sources / sizeof *sources; i++) {
        id source = atomic_load(&sources[i]);
        const char *body = source ? text(source) : NULL;
        if (body && strstr(body, function)) return body;
    }
    return NULL;
}

// The shaders part saves every shader and pipeline description, as reference for the native port. They come
// from the game, so they stay on the machine that made them. Written by the watch thread, not while drawing.
static bool save_shaders;
static _Atomic(id) descriptors[4096];

static void write_shaders(void) {
    static size_t shader, pipeline;
    void *pool = pool_push();
    for (id s; shader < 4096 && (s = atomic_load(&sources[shader])); shader++) save_text("library", shader, text(s));
    for (id d; pipeline < 4096 && (d = atomic_load(&descriptors[pipeline])); pipeline++) save_text("descriptor", pipeline, text(d));
    pool_pop(pool);
}

// Metal rejects a shader that writes floats into a whole-number target. Rebuild it to write the same bits.
static id repaired_pipeline(id device, id descriptor, const char *source, const char *function, id *error) {
    id string = get_class("NSString"), targets = SEND(id)(descriptor, sel("colorAttachments")), state = NULL;
    char *body = NULL;
    for (unsigned long i = 0; i < 8; i++) {
        id target = SEND(id, unsigned long)(targets, sel("objectAtIndexedSubscript:"), i);
        if (SEND(unsigned long)(target, sel("pixelFormat")) != 13) continue;  // MTLPixelFormatR8Uint
        char *next = x2a_uint_output(body ? body : source, (int)i);
        free(body);
        if (!(body = next)) return NULL;
    }
    if (!body) return NULL;
    id library = SEND(id, id, id, id *)(device, sel("newLibraryWithSource:options:error:"),
                                        SEND(id, const char *)(string, sel("stringWithUTF8String:"), body), NULL, error);
    free(body);
    id fragment = library ? SEND(id, id)(library, sel("newFunctionWithName:"), SEND(id, const char *)(string, sel("stringWithUTF8String:"), function)) : NULL;
    if (fragment) {
        id copy = SEND(id)(descriptor, sel("copy"));
        SEND(void, id)(copy, sel("setFragmentFunction:"), fragment);
        state = SEND(id, id, id *)(device, sel("newRenderPipelineStateWithDescriptor:error:"), copy, error);
        SEND(void)(copy, sel("release"));
        SEND(void)(fragment, sel("release"));
    }
    if (library) SEND(void)(library, sel("release"));
    return state;
}

static id new_pipeline(id self, SEL command, id descriptor, id *error) {
    (void)command;
    id local = NULL;
    uint64_t start = now();
    id state = SEND(id, id, id *)(self, sel("newRenderPipelineStateWithDescriptor:error:"), descriptor, &local);
    atomic_fetch_add_explicit(&pipeline_ns, now() - start, memory_order_relaxed);
    uint64_t index = atomic_fetch_add_explicit(&pipelines, 1, memory_order_relaxed);
    if (save_shaders && index < 4096) atomic_store(&descriptors[index], SEND(id)(descriptor, sel("copy")));
    if (!state) {
        const char *function = function_name(descriptor, "fragmentFunction"), *source = source_of(function);
        id reason = local;
        if (source && (state = repaired_pipeline(self, descriptor, source, function, &local))) {
            note("PIPELINE REPAIRED fragment=%s: %.300s", function, text(reason));
            local = NULL;
        } else {
            uint64_t n = atomic_fetch_add(&pipelines_failed, 1);
            if (n < 200) {
                note("PIPELINE FAILED %llu vertex=%s fragment=%s: %.900s", (unsigned long long)n,
                     function_name(descriptor, "vertexFunction"), function, text(reason));
                if (local != reason) note("PIPELINE REPAIR FAILED %llu: %.900s", (unsigned long long)n, text(local));
                save_text("pipeline", n, text(descriptor));
                if (source) save_text("fragment", n, source);
            }
        }
    }
    if (error) *error = local;
    return state;
}

static id new_library(id self, SEL command, id source, id options, id *error) {
    (void)command;
    id local = NULL;
    uint64_t start = now();
    id library = SEND(id, id, id, id *)(self, sel("newLibraryWithSource:options:error:"), source, options, &local);
    atomic_fetch_add_explicit(&library_ns, now() - start, memory_order_relaxed);
    uint64_t index = atomic_fetch_add_explicit(&libraries, 1, memory_order_relaxed);
    if (index < sizeof sources / sizeof *sources) atomic_store(&sources[index], SEND(id)(source, sel("copy")));
    if (!library) {
        uint64_t n = atomic_fetch_add(&libraries_failed, 1);
        if (n < 200) {
            note("SHADER FAILED %llu: %.900s", (unsigned long long)n, text(local));
            save_text("shader", n, text(source));
            save_text("shader-error", n, text(local));
        }
    }
    if (error) *error = local;
    return library;
}

// ---- frames. A slow frame is logged with the time each known cause took since the frame before it.
#define SLOW_MS 60
static _Atomic uint64_t gc_ns, drawable_ns, frame_start;
static _Atomic bool startup_done;
static uint64_t gc_start;
static double frame_seconds;
static pthread_t main_thread, render_thread;

static void gc_began(void) { gc_start = now(); }
static void gc_ended(void) { atomic_fetch_add_explicit(&gc_ns, now() - gc_start, memory_order_relaxed); }

// ---- passes. Every few seconds, time each render pass of one frame on the graphics chip.
#define S_RENDER_PASS 0x32eb060
#define PASSES 512
#define TARGETS 6  // five colors and depth
#define PASS_SECONDS 3
enum { IDLE, RECORDING, WAITING };
static struct { uint64_t draws; struct { uint16_t width, height, format; uint8_t load, store; } target[TARGETS]; } passes[PASSES];
static _Atomic uint32_t pass_count;
static _Atomic int pass_state;
static bool time_passes;
static uint64_t pass_from, pass_to, pass_cpu, pass_gpu;
static id pass_samples, pass_device;

static id new_samples(id device) {
    id sets = SEND(id)(device, sel("counterSets")), stamps = NULL;
    for (unsigned long i = 0, n = sets ? SEND(unsigned long)(sets, sel("count")) : 0; i < n; i++) {
        id set = SEND(id, unsigned long)(sets, sel("objectAtIndex:"), i);
        if (!strcmp(text(SEND(id)(set, sel("name"))), "timestamp")) stamps = set;
    }
    // 0 is MTLCounterSamplingPointAtStageBoundary.
    if (!stamps || !SEND(bool, unsigned long)(device, sel("supportsCounterSampling:"), 0)) return NULL;
    id wanted = SEND(id)(SEND(id)(get_class("MTLCounterSampleBufferDescriptor"), sel("alloc")), sel("init")), error = NULL;
    SEND(void, id)(wanted, sel("setCounterSet:"), stamps);
    SEND(void, unsigned long)(wanted, sel("setStorageMode:"), 0);
    SEND(void, unsigned long)(wanted, sel("setSampleCount:"), PASSES * 4);
    id samples = SEND(id, id, id *)(device, sel("newCounterSampleBufferWithDescriptor:error:"), wanted, &error);
    SEND(void)(wanted, sel("release"));
    if (!samples) note("SKIP passes: %.300s", text(error));
    return samples;
}

// Called at each frame boundary, on the thread that draws.
static void next_pass_frame(id layer) {
    int state = atomic_load(&pass_state);
    if (state == RECORDING) {
        pass_to = now();
        atomic_store(&pass_state, WAITING);
    } else if (state == IDLE && now() - pass_to > PASS_SECONDS * 1000000000ull) {
        pass_device = SEND(id)(layer, sel("device"));
        if (!pass_device || !(pass_samples = new_samples(pass_device))) {
            time_passes = false;
            return;
        }
        uint64_t cpu;
        SEND(void, uint64_t *, uint64_t *)(pass_device, sel("sampleTimestamps:gpuTimestamp:"), &cpu, &pass_gpu);
        pass_cpu = pass_from = now();
        atomic_store(&pass_count, 0);
        atomic_store(&pass_state, RECORDING);
    }
}

static id render_pass(id self, SEL command, id descriptor) {
    (void)command;
    SEL original = sel("renderCommandEncoderWithDescriptor:");
    uint32_t n = atomic_load(&pass_state) == RECORDING ? atomic_fetch_add(&pass_count, 1) : PASSES;
    if (n >= PASSES) return SEND(id, id)(self, original, descriptor);
    passes[n].draws = atomic_load(&draws);
    id colors = SEND(id)(descriptor, sel("colorAttachments"));
    for (unsigned long i = 0; i < TARGETS; i++) {
        id target = i < TARGETS - 1 ? SEND(id, unsigned long)(colors, sel("objectAtIndexedSubscript:"), i) : SEND(id)(descriptor, sel("depthAttachment"));
        id texture = target ? SEND(id)(target, sel("texture")) : NULL;
        memset(&passes[n].target[i], 0, sizeof passes[n].target[i]);
        if (!texture) continue;
        passes[n].target[i].width = (uint16_t)SEND(unsigned long)(texture, sel("width"));
        passes[n].target[i].height = (uint16_t)SEND(unsigned long)(texture, sel("height"));
        passes[n].target[i].format = (uint16_t)SEND(unsigned long)(texture, sel("pixelFormat"));
        passes[n].target[i].load = (uint8_t)SEND(unsigned long)(target, sel("loadAction"));
        passes[n].target[i].store = (uint8_t)SEND(unsigned long)(target, sel("storeAction"));
    }
    static const char *const point[4] = {"setStartOfVertexSampleIndex:", "setEndOfVertexSampleIndex:", "setStartOfFragmentSampleIndex:", "setEndOfFragmentSampleIndex:"};
    id sample = SEND(id, unsigned long)(SEND(id)(descriptor, sel("sampleBufferAttachments")), sel("objectAtIndexedSubscript:"), 0);
    SEND(void, id)(sample, sel("setSampleBuffer:"), pass_samples);
    for (unsigned long i = 0; i < 4; i++) SEND(void, unsigned long)(sample, sel(point[i]), n * 4 + i);
    id encoder = SEND(id, id)(self, original, descriptor);
    SEND(void, id)(sample, sel("setSampleBuffer:"), NULL);  // the game may use this descriptor again
    return encoder;
}

// Runs on the watch thread, a second after the frame, when the graphics chip has certainly finished it.
static void write_passes(void) {
    if (atomic_load(&pass_state) != WAITING || now() - pass_to < 1000000000ull) return;
    void *pool = pool_push();
    uint32_t count = atomic_load(&pass_count);
    if (count > PASSES) count = PASSES;
    uint64_t cpu, gpu;
    SEND(void, uint64_t *, uint64_t *)(pass_device, sel("sampleTimestamps:gpuTimestamp:"), &cpu, &gpu);
    double tick = gpu > pass_gpu ? (double)(now() - pass_cpu) / (double)(gpu - pass_gpu) / 1e6 : 0;  // milliseconds
    // An NSRange travels in two registers, like two separate numbers.
    id data = count ? SEND(id, unsigned long, unsigned long)(pass_samples, sel("resolveCounterRange:"), 0, count * 4) : NULL;
    const uint64_t *t = data && SEND(unsigned long)(data, sel("length")) >= count * 32 ? SEND(const uint64_t *)(data, sel("bytes")) : NULL;
    note("PASSES %u in a frame of %.1f ms, from %.3f", count, (double)(pass_to - pass_from) / 1e6, (double)(pass_from - t0) / 1e9);
    for (uint32_t n = 0; t && n < count; n++) {
        const uint64_t *at = t + n * 4;
        char line[400];
        int used = 0;
        for (int i = 0; i < TARGETS; i++)
            if (passes[n].target[i].width)
                used += snprintf(line + used, sizeof line - (size_t)used, " %s%dx%d/%d/%d/%d", i == TARGETS - 1 ? "depth=" : "", passes[n].target[i].width,
                                 passes[n].target[i].height, passes[n].target[i].format, passes[n].target[i].load, passes[n].target[i].store);
        line[used] = 0;
        uint64_t next = n + 1 < count ? passes[n + 1].draws : 0;
        note("PASS %u start=%.3f vertex=%.3f fragment=%.3f draws=%lld%s", n, (double)(int64_t)(at[0] - t[0]) * tick, (double)(int64_t)(at[1] - at[0]) * tick,
             (double)(int64_t)(at[3] - at[2]) * tick, next ? (long long)(next - passes[n].draws) : -1ll, line);
    }
    SEND(void)(pass_samples, sel("release"));
    pass_samples = NULL;
    atomic_store(&pass_state, IDLE);
    pool_pop(pool);
}

static id next_drawable(id self, SEL command) {
    (void)command;
    static uint64_t before[5];
    uint64_t start = now(), last = atomic_load(&frame_start);
    uint64_t after[5] = {atomic_load(&pipeline_ns), atomic_load(&library_ns), atomic_load(&gc_ns), atomic_load(&read_ns), atomic_load(&drawable_ns)};
    double ms[5];
    for (int i = 0; i < 5; i++) ms[i] = (double)(after[i] - before[i]) / 1e6, before[i] = after[i];
    if (last && start - last > SLOW_MS * 1000000ull && atomic_load(&startup_done))
        note("SLOW FRAME total=%.0f pipelines=%.0f shaders=%.0f gc=%.0f read=%.0f drawable=%.0f", (double)(start - last) / 1e6, ms[0], ms[1], ms[2], ms[3], ms[4]);
    render_thread = pthread_self();
    atomic_store(&frame_start, start);
    if (time_passes) next_pass_frame(self);
    id drawable = SEND(id)(self, sel("nextDrawable"));
    atomic_fetch_add_explicit(&drawable_ns, now() - start, memory_order_relaxed);
    return drawable;
}

// Frames that alternate between two durations look uneven. Holding each on screen for the same time does not.
static void present(id self, SEL command, id drawable) {
    (void)command;
    if (frame_seconds > 0) SEND(void, id, double)(self, sel("presentDrawable:afterMinimumDuration:"), drawable, frame_seconds);
    else SEND(void, id)(self, sel("presentDrawable:"), drawable);
}

static bool start_metal(bool with_passes) {
    sel = (SEL (*)(const char *))dlsym(RTLD_DEFAULT, "sel_registerName");
    msg = dlsym(RTLD_DEFAULT, "objc_msgSend");
    get_class = (id (*)(const char *))dlsym(RTLD_DEFAULT, "objc_getClass");
    bool (*add)(id, SEL, void *, const char *) = (bool (*)(id, SEL, void *, const char *))dlsym(RTLD_DEFAULT, "class_addMethod");
    pool_push = (void *(*)(void))dlsym(RTLD_DEFAULT, "objc_autoreleasePoolPush");
    pool_pop = (void (*)(void *))dlsym(RTLD_DEFAULT, "objc_autoreleasePoolPop");
    if (!sel || !msg || !get_class || !add || !pool_push || !pool_pop) return false;
    id root = get_class("NSObject");
    SEL *pipeline = AT(SEL *, S_PIPELINE), *library = AT(SEL *, S_LIBRARY), *drawable = AT(SEL *, S_DRAWABLE), *shown = AT(SEL *, S_PRESENT);
    SEL mine_pipeline = sel("x2a_newRenderPipelineStateWithDescriptor:error:"), mine_library = sel("x2a_newLibraryWithSource:options:error:");
    SEL mine_drawable = sel("x2a_nextDrawable"), mine_present = sel("x2a_presentDrawable:");
    if (*pipeline != sel("newRenderPipelineStateWithDescriptor:error:") || *library != sel("newLibraryWithSource:options:error:") ||
        *drawable != sel("nextDrawable") || *shown != sel("presentDrawable:")) {
        note("SKIP metal: unexpected selectors");
        return false;
    }
    for (int i = 0; i < DRAWS; i++)
        if (*AT(uintptr_t *, V_ENCODER + draw_slot[i]) != base + draw_code[i]) return false;
    if (*AT(uintptr_t *, V_ENCODER + 0x38) != base + 0x18f5290 || *AT(uintptr_t *, V_ENCODER + 0x1f0) != base + 0x18f4ef0) return false;
    if (!add(root, mine_pipeline, (void *)new_pipeline, "@@:@^@") || !add(root, mine_library, (void *)new_library, "@@:@@^@") ||
        !add(root, mine_drawable, (void *)next_drawable, "@@:") || !add(root, mine_present, (void *)present, "v@:@")) return false;
    set_pipeline_orig = AT(call_fn, 0x18f5290);
    begin_orig = AT(call_fn, 0x18f4ef0);
    for (int i = 0; i < DRAWS; i++) {
        draw_orig[i] = AT(call_fn, draw_code[i]);
        swap(V_ENCODER + draw_slot[i], draw_code[i], (void *)draw_hook[i]);
    }
    swap(V_ENCODER + 0x38, 0x18f5290, (void *)hook_set_pipeline);
    swap(V_ENCODER + 0x1f0, 0x18f4ef0, (void *)hook_begin);
    *pipeline = mine_pipeline;
    *library = mine_library;
    *drawable = mine_drawable;
    *shown = mine_present;
    if (with_passes) {
        SEL *pass = AT(SEL *, S_RENDER_PASS), mine = sel("x2a_renderCommandEncoderWithDescriptor:");
        time_passes = *pass == sel("renderCommandEncoderWithDescriptor:") && add(root, mine, (void *)render_pass, "@@:@");
        if (time_passes) *pass = mine;
        note(time_passes ? "passes on" : "SKIP passes");
    }
    const char *fps = getenv("X2A_FPS");
    if (fps && atof(fps) > 0) frame_seconds = 1 / atof(fps) - .001;  // just under, so rounding never adds a refresh
    return true;
}

// ---------------------------------------------------------------- menu
// A key press can make macOS fill the application's Services menu. That asks another program for the user's shortcuts,
// and the game stands still until it answers: three seconds in one run. Give macOS an empty menu that is not on screen.
static void drop_services(void *unused) {
    (void)unused;
    id app = SEND(id)(get_class("NSApplication"), sel("sharedApplication")), old = SEND(id)(app, sel("servicesMenu"));
    if (!old) return;
    SEND(void, id)(app, sel("setServicesMenu:"), SEND(id)(SEND(id)(get_class("NSMenu"), sel("alloc")), sel("init")));
    SEND(void, id)(old, sel("setDelegate:"), NULL);
    note("menu on");
}
static bool quiet_menu;

// ---------------------------------------------------------------- trace
// Ask the game, render and main threads where they are, four times a second and all through a slow frame. Each walks its own
// stack in a signal handler, reading only the part of the stack in use.
#define DEPTH 24
#define STACKS 16384
static struct { _Atomic uint32_t ready; char thread; bool late; uint64_t at; int depth; uintptr_t pc[DEPTH]; } stacks[STACKS];
static _Atomic uint32_t stacks_taken;
static _Atomic bool late;

static void on_trace(int number, siginfo_t *info, void *context) {
    (void)number, (void)info;
    int saved = errno;
    uint32_t n = atomic_fetch_add(&stacks_taken, 1);
    if (n < STACKS) {
        const ucontext_t *u = context;
        uintptr_t top = (uintptr_t)pthread_get_stackaddr_np(pthread_self()), low = u->uc_mcontext->__ss.__rsp;
        uintptr_t frame = u->uc_mcontext->__ss.__rbp;
        int depth = 0;
        stacks[n].pc[depth++] = u->uc_mcontext->__ss.__rip;
        while (depth < DEPTH && frame >= low && frame + 16 <= top && !(frame & 7)) {
            uintptr_t next = ((uintptr_t *)frame)[0];
            stacks[n].pc[depth++] = ((uintptr_t *)frame)[1];
            if (next <= frame) break;
            frame = next;
        }
        stacks[n].thread = pthread_main_np() ? 'm' : pthread_equal(pthread_self(), render_thread) ? 'r' : 'g';
        stacks[n].late = late;
        stacks[n].at = now();
        stacks[n].depth = depth;
        atomic_store(&stacks[n].ready, 1);
    }
    errno = saved;
}

static pthread_t thread_named(const char *name) {
    thread_act_array_t threads;
    mach_msg_type_number_t count;
    pthread_t found = NULL;
    if (task_threads(mach_task_self(), &threads, &count)) return NULL;
    for (mach_msg_type_number_t i = 0; i < count; i++) {
        char seen[64] = "";
        pthread_t p = pthread_from_mach_thread_np(threads[i]);
        if (p && !pthread_getname_np(p, seen, sizeof seen) && !strcmp(seen, name)) found = p;
        mach_port_deallocate(mach_task_self(), threads[i]);
    }
    vm_deallocate(mach_task_self(), (vm_address_t)threads, count * sizeof *threads);
    return found;
}

// Game frames print as image offsets, others as the nearest exported name.
static void write_stacks(void) {
    static uint32_t written;
    for (; written < STACKS && atomic_load(&stacks[written].ready); written++) {
        char line[1600];
        int n = 0;
        for (int i = 0; i < stacks[written].depth && n < (int)sizeof line - 80; i++) {
            Dl_info where = {0};
            uintptr_t pc = stacks[written].pc[i];
            dladdr((void *)pc, &where);
            if ((uintptr_t)where.dli_fbase == base) n += snprintf(line + n, sizeof line - (size_t)n, " %#lx", (unsigned long)(pc - base));
            else n += snprintf(line + n, sizeof line - (size_t)n, " %.60s", where.dli_sname ? where.dli_sname : "?");
        }
        note("STACK %s %s at %.3f:%s", stacks[written].late ? "slow" : "usual", stacks[written].thread == 'm' ? "main" : stacks[written].thread == 'r' ? "render" : "game", (double)(stacks[written].at - t0) / 1e9, line);
    }
}

static void trace_threads(bool regular) {
    static pthread_t game;
    static bool armed;
    if (!armed) {
        armed = true;
        game = thread_named("WinMain");
        struct sigaction act = {.sa_sigaction = on_trace, .sa_flags = SA_SIGINFO | SA_RESTART}, old;
        if (!game || sigaction(SIGPROF, NULL, &old) || old.sa_handler != SIG_DFL || sigaction(SIGPROF, &act, NULL)) game = NULL;
        note(game ? "trace on" : "SKIP trace");
    }
    uint64_t start = atomic_load(&frame_start);
    late = start && now() - start >= SLOW_MS * 1000000ull;
    if (!game || !start || !(late || regular) || atomic_load(&stacks_taken) >= STACKS) return;
    pthread_kill(game, SIGPROF);
    pthread_kill(main_thread, SIGPROF);
    if (!pthread_equal(game, render_thread)) pthread_kill(render_thread, SIGPROF);
}

// ---------------------------------------------------------------- setup
static const struct mach_header_64 *game_image(void) {
    static const uint8_t uuid[16] = {0xEA, 0xBD, 0xC9, 0x45, 0x92, 0x6F, 0x3F, 0xB5, 0x9F, 0x13, 0x62, 0x6D, 0xB8, 0xFB, 0x4E, 0xB1};
    const struct mach_header_64 *h = (const struct mach_header_64 *)_dyld_get_image_header(0);
    if (!h || h->magic != MH_MAGIC_64 || h->cputype != CPU_TYPE_X86_64 || h->filetype != MH_EXECUTE) return NULL;
    const uint8_t *c = (const uint8_t *)(h + 1);
    for (uint32_t i = 0; i < h->ncmds; i++) {
        const struct load_command *lc = (const struct load_command *)c;
        if (lc->cmd == LC_UUID) return memcmp(((const struct uuid_command *)lc)->uuid, uuid, 16) ? NULL : h;
        c += lc->cmdsize;
    }
    return NULL;
}

// Points one of the game's own lazy imports at a replacement. Other libraries are unaffected.
static bool rebind(const struct mach_header_64 *h, const char *name, void *replacement) {
    const struct section_64 *lazy = NULL;
    const struct symtab_command *sym = NULL;
    const struct dysymtab_command *dy = NULL;
    uintptr_t linkedit = 0;
    const uint8_t *c = (const uint8_t *)(h + 1);
    for (uint32_t i = 0; i < h->ncmds; i++) {
        const struct load_command *lc = (const struct load_command *)c;
        if (lc->cmd == LC_SYMTAB) sym = (const struct symtab_command *)lc;
        if (lc->cmd == LC_DYSYMTAB) dy = (const struct dysymtab_command *)lc;
        if (lc->cmd == LC_SEGMENT_64) {
            const struct segment_command_64 *s = (const struct segment_command_64 *)lc;
            if (!strcmp(s->segname, "__LINKEDIT")) linkedit = base + (s->vmaddr - 0x100000000) - s->fileoff;
            const struct section_64 *x = (const struct section_64 *)(s + 1);
            for (uint32_t k = 0; k < s->nsects; k++)
                if (!strncmp(x[k].sectname, "__la_symbol_ptr", 16)) lazy = &x[k];
        }
        c += lc->cmdsize;
    }
    if (!lazy || !sym || !dy || !linkedit) return false;
    const uint32_t *indirect = (const uint32_t *)(linkedit + dy->indirectsymoff);
    const struct nlist_64 *symbols = (const struct nlist_64 *)(linkedit + sym->symoff);
    const char *strings = (const char *)(linkedit + sym->stroff);
    void **entries = AT(void **, lazy->addr - 0x100000000);
    for (uint64_t i = 0; i < lazy->size / 8; i++) {
        uint32_t k = indirect[lazy->reserved1 + i];
        if (k & (INDIRECT_SYMBOL_LOCAL | INDIRECT_SYMBOL_ABS)) continue;
        if (!strcmp(strings + symbols[k].n_un.n_strx, name)) {
            entries[i] = replacement;
            return true;
        }
    }
    return false;
}

static void counters(void) {
#define L(x) ((unsigned long long)atomic_load(&x))
    note("alloc malloc=%llu realloc=%llu foreign=%llu | find walks=%llu hits=%llu other=%llu s=%.2f | loc missing=%llu avoided=%llu | "
         "read grown=%llu direct=%llu MB=%llu s=%.2f pauses=%llu | metal pipelines=%llu s=%.2f failed=%llu shaders=%llu s=%.2f failed=%llu skipped=%llu",
         L(n_malloc), L(n_realloc), L(n_foreign), L(find_walks), L(find_hits), L(find_other), (double)L(find_ns) / 1e9,
         L(loc_misses), L(loc_hits), L(precache_grown), L(direct_reads), L(direct_bytes) >> 20, (double)L(read_ns) / 1e9, L(pauses),
         L(pipelines), (double)L(pipeline_ns) / 1e9, L(pipelines_failed), L(libraries), (double)L(library_ns) / 1e9, L(libraries_failed), L(skipped));
}

// The busiest threads since the last call, as a share of one core. One near 100% is what limits the frame rate.
static void thread_load(void) {
    static struct { uint64_t id, used; } last[512];
    static uint64_t since;
    struct { double share; char name[40]; } top[6] = {0};
    thread_act_array_t threads;
    mach_msg_type_number_t count;
    if (task_threads(mach_task_self(), &threads, &count)) return;
    uint64_t time = now();
    double wall = (double)(time - since) / 1e9;
    for (mach_msg_type_number_t i = 0; i < count; i++) {
        thread_basic_info_data_t load;
        thread_identifier_info_data_t who;
        mach_msg_type_number_t a = THREAD_BASIC_INFO_COUNT, b = THREAD_IDENTIFIER_INFO_COUNT;
        if (!thread_info(threads[i], THREAD_BASIC_INFO, (thread_info_t)&load, &a) &&
            !thread_info(threads[i], THREAD_IDENTIFIER_INFO, (thread_info_t)&who, &b)) {
            uint64_t used = (uint64_t)(load.user_time.seconds + load.system_time.seconds) * 1000000 +
                            (uint64_t)(load.user_time.microseconds + load.system_time.microseconds);
            size_t k = 0;
            while (k < 511 && last[k].id && last[k].id != who.thread_id) k++;
            double share = last[k].id == who.thread_id ? (double)(used - last[k].used) / 1e4 / wall : 0;
            last[k].id = who.thread_id, last[k].used = used;
            for (int t = 0; t < 6; t++) {
                if (share <= top[t].share) continue;
                memmove(&top[t + 1], &top[t], (size_t)(5 - t) * sizeof *top);
                thread_extended_info_data_t more = {0};
                mach_msg_type_number_t c = THREAD_EXTENDED_INFO_COUNT;
                thread_info(threads[i], THREAD_EXTENDED_INFO, (thread_info_t)&more, &c);
                top[t].share = share;
                snprintf(top[t].name, sizeof top[t].name, "%.18s#%llu", more.pth_name, (unsigned long long)who.thread_id);
                break;
            }
        }
        mach_port_deallocate(mach_task_self(), threads[i]);
    }
    vm_deallocate(mach_task_self(), (vm_address_t)threads, count * sizeof *threads);
    if (since)
        note("threads %s=%.0f%% %s=%.0f%% %s=%.0f%% %s=%.0f%% %s=%.0f%% %s=%.0f%%", top[0].name, top[0].share, top[1].name, top[1].share,
             top[2].name, top[2].share, top[3].name, top[3].share, top[4].name, top[4].share, top[5].name, top[5].share);
    since = time;
}

static void *watch(void *trace) {
    const volatile int *running = AT(const volatile int *, 0x35d5ad0);
    bool started = false;
    for (int tick = 1;; tick++) {
        usleep(20000);
        if (!started && *running) {
            started = true;
            // The engine calls every entry in two lists of ten callbacks around a collection. Use a free one in each.
            void **before = AT(void **, 0x364cf10), **after = AT(void **, 0x364cf60);
            int i = 9, k = 9;
            while (i >= 0 && before[i]) i--;
            while (k >= 0 && after[k]) k--;
            if (i >= 0 && k >= 0) after[k] = (void *)gc_ended, before[i] = (void *)gc_began;
            else note("SKIP gc timing: no free callback");
            atomic_store(&startup_done, true);
            if (quiet_menu) dispatch_async_f(dispatch_get_main_queue(), NULL, drop_services);
            note("ENGINE READY (startup finished, first menu frame next)");
            counters();
        }
        if (started && trace) trace_threads(tick % 12 == 0), write_stacks();
        if (save_shaders && tick % 50 == 0) write_shaders();
        if (time_passes) write_passes();
        if (prefetch && tick % 250 == 0) write_reads();
        if (tick % 250 == 0) counters(), thread_load();
    }
    return NULL;
}

__attribute__((constructor)) static void start(void) {
    const char *parts = getenv("X2A"), *folder = getenv("X2A_DIR");
    const struct mach_header_64 *h = parts ? game_image() : NULL;
    if (!h) return;
    t0 = now();
    base = (uintptr_t)h;
    main_thread = pthread_self();  // constructors run on it
    if (folder) {
        char path[1100];
        snprintf(dir, sizeof dir, "%s", folder);
        snprintf(path, sizeof path, "%s/accel.log", dir);
        log_fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    }
    note("parts requested: %s", parts);
    if (strstr(parts, "alloc")) {
        if (*AT(uintptr_t *, V_MALLOC) == base + 0x539ef0 && *AT(uintptr_t *, V_REALLOC) == base + 0x539f10 &&
            *AT(uintptr_t *, V_FREE) == base + 0x539f60 && !*AT(void **, 0x35cda48) && x2a_zone_register()) {
            mi_option_set(mi_option_purge_delay, 1000);
            free_orig = AT(engine_free_fn, 0x539f60);
            swap(V_MALLOC, 0x539ef0, (void *)hook_malloc);
            swap(V_REALLOC, 0x539f10, (void *)hook_realloc);
            swap(V_FREE, 0x539f60, (void *)hook_free);
            note("alloc on");
        } else note("SKIP alloc: unexpected state");
    }
    if (strstr(parts, "find")) {
        findfiles_orig = AT(findfiles_fn, 0x646910);
        if (swap(V_FINDFILES, 0x646910, (void *)hook_findfiles)) note("find on");
    }
    if (strstr(parts, "loc")) {
        filesize_orig = AT(filesize_fn, 0x644f00);
        if (swap(V_FILESIZE, 0x644f00, (void *)hook_filesize)) note("loc on");
    }
    if (strstr(parts, "read")) {
        precache_orig = AT(precache_fn, 0x11eb4d0);
        if (swap(V_PRECACHE, 0x11eb4d0, (void *)hook_precache) && rebind(h, "_fread", (void *)import_fread)) {
            note("read on");
            if (strstr(parts, "prefetch")) start_prefetch();
        }
    }
    if (strstr(parts, "text")) note(rebind(h, "___tolower", (void *)import_tolower) ? "text on" : "SKIP text");
    if (strstr(parts, "wait")) {
        // The exact bytes of the polling loop, so the return address below is known to be the right one.
        static const uint8_t loop[] = {0x0f, 0x57, 0xc0, 0xe8, 0x72, 0xe3, 0xfb, 0xff, 0x83, 0xbb, 0xd0, 0, 0, 0, 0, 0x75, 0xd9};
        mach_timebase_info_data_t unit;
        bool ok = !memcmp(AT(void *, 0x11eb866), loop, sizeof loop) && !mach_timebase_info(&unit);
        if (ok) pause_ticks = 25000ull * unit.denom / unit.numer;
        note(ok && rebind(h, "_sched_yield", (void *)import_yield) ? "wait on" : "SKIP wait");
    }
    if (strstr(parts, "overlap")) {
        // Only at startup: visibility histories take their length from this when they are created.
        int *count = AT(int *, V_GPU_COUNT);
        bool ok = *count == 1;
        if (ok) *count = 2;
        note(ok ? "overlap on" : "SKIP overlap");
    }
    if (strstr(parts, "metal")) {
        bool on = start_metal(strstr(parts, "passes"));
        save_shaders = on && strstr(parts, "shaders");
        quiet_menu = on && strstr(parts, "menu");
        note(on ? "metal on" : "SKIP metal");
    }
    pthread_t t;
    if (!pthread_create(&t, NULL, watch, strstr(parts, "trace") ? &t0 : NULL)) pthread_detach(t);
}
