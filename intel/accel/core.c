#include "accel.h"
#include <errno.h>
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
