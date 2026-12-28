#include "accel.h"
#include <errno.h>
#ifdef __APPLE__
#include <malloc/malloc.h>
#endif
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "mimalloc.h"

// ---- allocation. The original never returned less than 32-byte alignment, so neither does this.
// Small blocks come back zeroed, as they do from the current system allocator.
#define ZEROED 1024
static size_t rounded(uint32_t size) { return size <= 8192 ? ((size_t)size + 31) & ~(size_t)31 : size; }

void *x2a_alloc(uint32_t size, uint32_t align) {
    size_t a = align < 32 ? 32 : align, n = size ? rounded(size) : 32;
    return n <= ZEROED ? mi_zalloc_aligned(n, a) : mi_malloc_aligned(n, a);
}

void *x2a_resize(void *p, uint32_t size, uint32_t align) {
    size_t a = align < 32 ? 32 : align, usable = mi_usable_size(p), n = rounded(size);
    if (n <= usable && n >= usable / 2 && ((uintptr_t)p & (a - 1)) == 0) return p;
    void *fresh = x2a_alloc(size, align);
    if (!fresh) return NULL;
    memcpy(fresh, p, usable < n ? usable : n);
    mi_free(p);
    return fresh;
}

// ---- text. The engine compares text one letter at a time through the system's locale-aware lookup. For
// ASCII letters every macOS locale gives the same answer, which accel-test checks before each launch.
int x2a_fold(int c, int (*system)(int)) {
    return (unsigned)c < 128 ? c + ((unsigned)(c - 'A') < 26 ? 32 : 0) : system(c);
}

// ---- wait. Decides when a busy polling loop should pause. The first 200 us stay a pure spin, so short
// waits finish as before. After that, every 16th poll pauses. A gap between polls means a new wait.
bool x2a_should_pause(x2a_spin *s, uint64_t now) {
    if (now - s->last >= 100000) *s = (x2a_spin){.start = now};
    s->last = now;
    return now - s->start >= 200000 && ++s->polls % 16 == 0;
}

// ---- shaders. Direct3D lets a shader write its raw register bits to a whole-number target. Metal needs
// the output declared as whole numbers. Handles only whole assignments, the form Feral's translator
// gives a plain fill, and returns NULL for anything else.
char *x2a_uint_output(const char *source, int target) {
    char declared[64], assigned[32], used[32];
    snprintf(declared, sizeof declared, "float4 o%d [[ color(%d) ]];", target, target);
    snprintf(assigned, sizeof assigned, "output.o%d = ", target);
    snprintf(used, sizeof used, "output.o%d", target);
    const char *d = strstr(source, declared), *a = strstr(source, assigned), *end = a ? strchr(a, ';') : NULL;
    if (!d || !end || a < d || strstr(source, used) != a || strstr(a + strlen(used), used)) return NULL;
    size_t room = strlen(source) + 32;
    char *out = malloc(room);
    const char *value = a + strlen(assigned);
    if (out)
        snprintf(out, room, "%.*suint4%.*sas_type<uint4>(%.*s)%s", (int)(d - source), source, (int)(value - d - 6), d + 6,
                 (int)(end - value), value, end);
    return out;
}

#ifdef __APPLE__
// ---- system heap. Memory crosses between the engine's allocator and the system's: libc++, for one,
// frees each std::thread's record at thread exit with the system free. Registering a malloc zone lets
// the system's free, realloc and malloc_size recognise these blocks wherever they are called from.
static size_t zone_size(malloc_zone_t *z, const void *p) { (void)z; return mi_is_in_heap_region(p) ? mi_usable_size(p) : 0; }
static void *zone_malloc(malloc_zone_t *z, size_t n) { (void)z; return mi_malloc(n); }
static void *zone_calloc(malloc_zone_t *z, size_t count, size_t n) { (void)z; return mi_calloc(count, n); }
static void *zone_valloc(malloc_zone_t *z, size_t n) { (void)z; return mi_valloc(n); }
static void *zone_memalign(malloc_zone_t *z, size_t align, size_t n) { (void)z; return mi_memalign(align, n); }
static void *zone_realloc(malloc_zone_t *z, void *p, size_t n) { (void)z; return mi_realloc(p, n); }
static void zone_free(malloc_zone_t *z, void *p) { (void)z; mi_free(p); }
static void zone_free_sized(malloc_zone_t *z, void *p, size_t n) { (void)z, (void)n; mi_free(p); }
static void zone_destroy(malloc_zone_t *z) { (void)z; }

static kern_return_t zone_enumerate(task_t t, void *c, unsigned m, vm_address_t a, memory_reader_t r, vm_range_recorder_t f) {
    (void)t, (void)c, (void)m, (void)a, (void)r, (void)f;
    return KERN_SUCCESS;
}
static size_t zone_good_size(malloc_zone_t *z, size_t n) { (void)z; return mi_good_size(n); }
static boolean_t zone_check(malloc_zone_t *z) { (void)z; return true; }
static void zone_print(malloc_zone_t *z, boolean_t verbose) { (void)z, (void)verbose; }
static void zone_log(malloc_zone_t *z, void *p) { (void)z, (void)p; }
static void zone_lock(malloc_zone_t *z) { (void)z; }
static void zone_statistics(malloc_zone_t *z, malloc_statistics_t *s) { (void)z; memset(s, 0, sizeof *s); }
static boolean_t zone_locked(malloc_zone_t *z) { (void)z; return false; }

bool x2a_zone_register(void) {
    static malloc_introspection_t introspection = {
        .enumerator = zone_enumerate, .good_size = zone_good_size, .check = zone_check, .print = zone_print, .log = zone_log,
        .force_lock = zone_lock, .force_unlock = zone_lock, .statistics = zone_statistics, .zone_locked = zone_locked,
    };
    static malloc_zone_t zone = {
        .size = zone_size, .malloc = zone_malloc, .calloc = zone_calloc, .valloc = zone_valloc, .free = zone_free,
        .realloc = zone_realloc, .destroy = zone_destroy, .zone_name = "x2a", .introspect = &introspection,
        .version = 6, .memalign = zone_memalign, .free_definite_size = zone_free_sized,
    };
    malloc_zone_register(&zone);
    void *p = x2a_alloc(100, 0);
    bool found = p && malloc_zone_from_ptr(p) == &zone;
    mi_free(p);
    return found;
}
#endif

// ---- paths
static uint16_t fold(uint16_t c) { return c >= 'A' && c <= 'Z' ? c + 32 : c == '/' ? '\\' : c; }

static bool contains(const uint16_t *s, const char *part) {
    for (; *s; s++) {
        size_t i = 0;
        while (part[i] && fold(s[i]) == (uint16_t)part[i]) i++;
        if (!part[i]) return true;
    }
    return false;
}

bool x2a_is_mod_path(const uint16_t *path) { return contains(path, "\\mods_lowercase\\"); }

bool x2a_is_localization(const uint16_t *path) {
    size_t n = 0;
    while (path[n]) n++;
    return n > 4 && n < 1024 && fold(path[n - 4]) == '.' && fold(path[n - 3]) == 'i' && fold(path[n - 2]) == 'n' &&
           fold(path[n - 1]) == 't' && contains(path, "\\localization\\");
}

// ---- folder listings
bool x2a_listing_add(x2a_listing *l, const uint16_t *name, bool dir) {
    uint32_t n = 0;
    bool plain = true;
    for (; name[n]; n++) plain = plain && name[n] < 128;
    if ((n == 1 && name[0] == '.') || (n == 2 && name[0] == '.' && name[1] == '.')) return true;
    if (!plain || !n) return false;
    if (l->count == l->room) {
        size_t room = l->room ? l->room * 2 : 16;
        x2a_entry *grown = realloc(l->entries, room * sizeof *grown);
        if (!grown) return false;
        l->entries = grown;
        l->room = room;
    }
    uint16_t *copy = malloc((n + 1) * 2);
    if (!copy) return false;
    memcpy(copy, name, (n + 1) * 2);
    l->entries[l->count++] = (x2a_entry){copy, n, dir};
    return true;
}

void x2a_listing_clear(x2a_listing *l) {
    for (size_t i = 0; i < l->count; i++) free(l->entries[i].name);
    free(l->entries);
    *l = (x2a_listing){0};
}

static bool same_name(const x2a_entry *a, const x2a_entry *b) {
    if (a->length != b->length) return false;
    for (uint32_t i = 0; i < a->length; i++) {
        uint16_t x = a->name[i], y = b->name[i];
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return false;
    }
    return true;
}

void x2a_listing_emit(const x2a_listing *l, FStringArray *out, int files, int dirs, void *(*resize)(void *, uint32_t)) {
    size_t *keep = malloc((l->count + 1) * sizeof *keep), n = 0;
    if (!keep) abort();
    for (size_t i = 0; i < l->count; i++) {
        const x2a_entry *e = &l->entries[i];
        if (!(e->dir ? dirs : files)) continue;
        bool duplicate = false;
        // Names inside one folder are unique on disk, so only an overlap of both folders needs comparing.
        if (i >= l->split && l->split)
            for (size_t k = 0; k < n && !duplicate; k++) duplicate = same_name(&l->entries[keep[k]], e);
        if (!duplicate) keep[n++] = i;
    }
    if (n) {
        out->data = resize(out->data, (uint32_t)(n * sizeof(FString)));
        out->num = out->max = (int32_t)n;
        for (size_t i = 0; i < n; i++) {
            const x2a_entry *e = &l->entries[keep[i]];
            uint32_t bytes = (e->length + 1) * 2;
            FString s = {resize(NULL, bytes), (int32_t)e->length + 1, (int32_t)e->length + 1};
            memcpy(s.data, e->name, bytes);
            out->data[i] = s;
        }
    }
    free(keep);
}

// ---- exact-spelling table. Slots are never moved or removed, so a returned value stays valid.
static uint64_t hash(const uint16_t *s) {
    uint64_t h = 1469598103934665603u;
    for (; *s; s++) h = (h ^ *s) * 1099511628211u;
    return h ^ h >> 29;
}
static bool equal(const uint16_t *a, const uint16_t *b) {
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

x2a_listing *x2a_table_get(x2a_table *t, const uint16_t *key) {
    if (!t->room) return NULL;
    uint64_t h = hash(key);
    for (size_t i = h & (t->room - 1); t->slots[i]; i = (i + 1) & (t->room - 1))
        if (t->slots[i]->hash == h && equal(t->slots[i]->key, key)) return &t->slots[i]->value;
    return NULL;
}

x2a_listing *x2a_table_put(x2a_table *t, const uint16_t *key, x2a_listing *value) {
    x2a_listing *old = x2a_table_get(t, key);
    if (old) {
        x2a_listing_clear(value);
        return old;
    }
    if (t->count * 2 >= t->room) {
        size_t room = t->room ? t->room * 2 : 1024;
        x2a_slot **slots = calloc(room, sizeof *slots);
        if (!slots) return NULL;
        for (size_t i = 0; i < t->room; i++) {
            if (!t->slots[i]) continue;
            size_t k = t->slots[i]->hash & (room - 1);
            while (slots[k]) k = (k + 1) & (room - 1);
            slots[k] = t->slots[i];
        }
        free(t->slots);
        t->slots = slots;
        t->room = room;
    }
    size_t n = 0;
    while (key[n]) n++;
    x2a_slot *s = malloc(sizeof *s);
    uint16_t *copy = malloc((n + 1) * 2);
    if (!s || !copy) {
        free(s);
        free(copy);
        return NULL;
    }
    memcpy(copy, key, (n + 1) * 2);
    *s = (x2a_slot){copy, hash(key), *value};
    size_t i = s->hash & (t->room - 1);
    while (t->slots[i]) i = (i + 1) & (t->room - 1);
    t->slots[i] = s;
    t->count++;
    return &s->value;
}

// ---- reads. `from`..`to` is what the archive already holds. The caller repeats the same request until
// the data arrives, so the answer must stay the same for the same state and never pass the file's end.
int x2a_grow_read(int offset, int count, int size, int from, int to, bool compressed, int ahead) {
    if (compressed || offset < 0 || count < 0 || count >= ahead || offset > size - count) return count;
    if (from <= offset && offset + count <= to) return count;
    int left = size - offset;
    return left < ahead ? left : ahead;
}

static bool more(void **items, uint32_t *room, uint32_t count, size_t size) {
    if (count < *room) return true;
    uint32_t next = *room ? *room * 2 : 256;
    void *p = realloc(*items, next * size);
    if (!p) return false;
    *items = p, *room = next;
    return true;
}

void x2a_reads_add(x2a_reads *r, const char *path, uint64_t offset, uint64_t size) {
    if (!size || offset + size > (uint64_t)X2A_BLOCK << 16) return;
    uint64_t h = 14695981039346656037ull;
    for (const char *c = path; *c; c++) h = (h ^ (uint8_t)*c) * 1099511628211ull;
    uint32_t f = 0, last = (uint32_t)((offset + size - 1) / X2A_BLOCK);
    while (f < r->file_count && (r->files[f].hash != h || strcmp(r->files[f].path, path))) f++;
    if (f == r->file_count) {
        char *copy = more((void **)&r->files, &r->file_room, r->file_count, sizeof *r->files) ? strdup(path) : NULL;
        if (!copy) return;
        r->files[r->file_count++] = (x2a_file){.path = copy, .hash = h};
    }
    x2a_file *file = &r->files[f];
    if (last >= file->blocks) {
        uint32_t blocks = last + 64;
        uint8_t *seen = realloc(file->seen, blocks);
        if (!seen) return;
        memset(seen + file->blocks, 0, blocks - file->blocks);
        file->seen = seen, file->blocks = blocks;
    }
    for (uint32_t b = (uint32_t)(offset / X2A_BLOCK); b <= last; b++) {
        if (file->seen[b] || !more((void **)&r->needs, &r->room, r->count, sizeof *r->needs)) continue;
        file->seen[b] = 1;
        r->needs[r->count++] = (x2a_need){f, b};
    }
}

uint32_t x2a_reads_run(const x2a_reads *r, uint32_t from, uint32_t most) {
    uint32_t n = 1;
    while (n < most && from + n < r->count && r->needs[from + n].file == r->needs[from].file && r->needs[from + n].block == r->needs[from].block + n) n++;
    return n;
}

#ifdef __APPLE__
// Read-only streams only: empty the library's buffer first, then read the rest straight into place.
#define S_RD 0x0004
#define S_WR 0x0008
#define S_RW 0x0010
#define S_OFFSET_KNOWN 0x1000
size_t x2a_fread(void *into, size_t size, size_t count, FILE *f, uint64_t *direct) {
    size_t total = size * count, done = 0;
    if (!size || count > ((size_t)1 << 30) / size || total < 8192 || !f) return fread(into, size, count, f);
    flockfile(f);
    if (!(f->_flags & S_RD) || (f->_flags & (S_WR | S_RW)) || f->_file < 0 || f->_ub._base || !f->_bf._base || f->_r < 0) {
        funlockfile(f);
        return fread(into, size, count, f);
    }
    size_t held = (size_t)f->_r < total ? (size_t)f->_r : total;
    memcpy(into, f->_p, held);
    f->_p += held;
    f->_r -= (int)held;
    done = held;
    if (done < total) {
        // The buffer no longer matches the file position, so mark it empty and its cached offset unknown.
        f->_p = f->_bf._base;
        f->_r = 0;
        f->_flags &= ~S_OFFSET_KNOWN;
        while (done < total) {
            ssize_t got = read(f->_file, (char *)into + done, total - done);
            if (got < 0 && errno == EINTR) continue;
            if (got <= 0) break;
            done += (size_t)got;
            *direct += (size_t)got;
        }
        // Let the library discover end of file or an error, so its flags are set as usual.
        if (done < total) done += fread((char *)into + done, 1, total - done, f);
    }
    funlockfile(f);
    return done / size;
}
#endif
