// Tests for core.c. On a Mac this also covers the direct reads. Prints PASS and exits 0, or aborts.
#include "accel.h"
#ifdef __APPLE__
#include <malloc/malloc.h>
#endif
#include <ctype.h>
#include <locale.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "mimalloc.h"
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static uint16_t *w(const char *s) {
    uint16_t *o = malloc((strlen(s) + 1) * 2);
    for (size_t i = 0; i <= strlen(s); i++) o[i] = (uint8_t)s[i];
    return o;
}
static bool is(const FString *s, const char *t) {
    if ((size_t)s->num != strlen(t) + 1) return false;
    for (int i = 0; i < s->num; i++) if (s->data[i] != (uint8_t)t[i]) return false;
    return true;
}
static void *grow(void *p, uint32_t n) { return p ? x2a_resize(p, n, 8) : x2a_alloc(n, 8); }

static void *churn(void *seed) {
    unsigned s = (unsigned)(uintptr_t)seed;
    enum { N = 2000 };
    static void *shared[N];
    struct { uint8_t *p; uint32_t n; uint8_t tag; } b[N] = {0};
    for (int k = 0; k < 400000; k++) {
        int i = rand_r(&s) % N;
        uint32_t n = 1 + rand_r(&s) % (rand_r(&s) % 50 ? 700 : 200000);
        uint32_t keep = b[i].p ? (b[i].n < n ? b[i].n : n) : 0;
        if (b[i].p) CHECK(b[i].p[0] == b[i].tag && b[i].p[b[i].n - 1] == b[i].tag);
        if (b[i].p && rand_r(&s) % 3 == 0) {  // hand over to another thread to free
            void *old = __atomic_exchange_n(&shared[i], (void *)b[i].p, __ATOMIC_ACQ_REL);
            if (old) { CHECK(mi_is_in_heap_region(old)); mi_free(old); }
            b[i].p = NULL, keep = 0;
        }
        uint32_t align = 8u << (rand_r(&s) % 6);
        uint8_t *p = b[i].p ? x2a_resize(b[i].p, n, align) : x2a_alloc(n, align);
        CHECK(p && ((uintptr_t)p & 31) == 0 && ((uintptr_t)p & (align - 1)) == 0);
        if (keep) CHECK(p[0] == b[i].tag && p[keep - 1] == b[i].tag);
        b[i].tag = (uint8_t)k, b[i].p = p, b[i].n = n;
        memset(p, b[i].tag, n);
    }
    return NULL;
}

#ifdef __APPLE__
// The system's own functions must accept our memory, including from a thread-exit destructor, which is
// how libc++ releases a std::thread's record.
static void *exit_with(void *key) {
    CHECK(!pthread_setspecific(*(pthread_key_t *)key, x2a_alloc(8, 0)));
    return NULL;
}
static void test_zone(void) {
    CHECK(x2a_zone_register());
    for (uint32_t n = 1; n < 3000000; n = n * 3 + 1) {
        uint8_t *p = x2a_alloc(n, 0);
        CHECK(malloc_size(p) >= n);
        p[0] = 7;
        p = realloc(p, n + 5000);
        CHECK(p && p[0] == 7);
        free(p);
        free(x2a_alloc(n, 4096));
    }
    void *system = malloc(100);
    CHECK(malloc_size(system) >= 100 && !mi_is_in_heap_region(system));
    free(system);
    pthread_key_t key;
    CHECK(!pthread_key_create(&key, free));
    for (int i = 0; i < 2000; i++) {
        pthread_t t;
        CHECK(!pthread_create(&t, NULL, exit_with, &key) && !pthread_join(t, NULL));
    }
    pthread_key_delete(key);
}

static void test_reads(void) {
    char path[] = "/tmp/x2a-read-XXXXXX";
    const char *tmp = getenv("TMPDIR");
    char mine[1024];
    snprintf(mine, sizeof mine, "%s", path);
    if (tmp) snprintf(mine, sizeof mine, "%s/x2a-read-XXXXXX", tmp);
    int fd = mkstemp(mine);
    CHECK(fd >= 0);
    enum { SIZE = 3000001 };
    uint8_t *data = malloc(SIZE), *a = malloc(SIZE), *b = malloc(SIZE);
    for (int i = 0; i < SIZE; i++) data[i] = (uint8_t)(rand() >> 7);
    CHECK(write(fd, data, SIZE) == SIZE);
    close(fd);
    FILE *f = fopen(mine, "rb"), *g = fopen(mine, "rb");
    CHECK(f && g);
    uint64_t direct = 0;
    for (int k = 0; k < 200000; k++) {
        if (rand() % 3) {
            long at = rand() % (SIZE + 100);
            int from = rand() % 3;
            if (from == SEEK_CUR) at = (rand() % 20000) - 10000;
            if (from == SEEK_END) at = -(rand() % SIZE);
            CHECK(fseeko(f, at, from) == fseeko(g, at, from));
        }
        CHECK(ftello(f) == ftello(g));
        size_t unit = rand() % 4 ? 1 : 1 + rand() % 40, n = rand() % 20 ? rand() % 40000 : rand() % 1000000;
        size_t x = x2a_fread(a, unit, n / unit, f, &direct), y = fread(b, unit, n / unit, g);
        CHECK(x == y && !memcmp(a, b, x * unit));
        CHECK(ftello(f) == ftello(g) && !feof(f) == !feof(g) && !ferror(f));
        if (rand() % 5 == 0) { int c = getc(f); CHECK(c == getc(g)); if (c != EOF && rand() % 2) { ungetc(c, f); ungetc(c, g); } }
    }
    CHECK(direct > 1000000);
    fclose(f), fclose(g), unlink(mine);
}
#endif

static int system_calls;
static int system_fold(int c) { return system_calls++, -c; }

static void test_text_and_wait(void) {
    CHECK(x2a_fold('A', system_fold) == 'a' && x2a_fold('Z', system_fold) == 'z' && x2a_fold('@', system_fold) == '@');
    CHECK(x2a_fold('[', system_fold) == '[' && x2a_fold(0, system_fold) == 0 && !system_calls);
    CHECK(x2a_fold(128, system_fold) == -128 && x2a_fold(-1, system_fold) == 1 && system_calls == 2);
#ifdef __APPLE__
    static const char *const names[] = {"C", "en_US.UTF-8", "en_AU.UTF-8", "tr_TR.UTF-8", "tr_TR.ISO8859-9", "lt_LT.UTF-8", "ja_JP.SJIS"};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        if (!setlocale(LC_ALL, names[i])) continue;
        for (int c = 0; c < 128; c++) CHECK(x2a_fold(c, system_fold) == __tolower(c));
    }
    setlocale(LC_ALL, "C");
#endif
    x2a_spin s = {0};
    uint64_t t = 1000000000;
    int early = 0, late = 0;
    for (int i = 0; i < 200; i++) early += x2a_should_pause(&s, t += 1000);
    for (int i = 0; i < 1600; i++) late += x2a_should_pause(&s, t += 1000);
    CHECK(!early && late == 100);
    CHECK(!x2a_should_pause(&s, t += 100000) && s.start == t);  // a gap starts a new wait
}

static void test_read_list(void) {
    x2a_reads r = {0};
    x2a_reads_add(&r, "/a", 0, 10), x2a_reads_add(&r, "/a", 5, X2A_BLOCK * 2), x2a_reads_add(&r, "/b", X2A_BLOCK * 200ull, 1);
    x2a_reads_add(&r, "/a", 100, 100), x2a_reads_add(&r, "/a", X2A_BLOCK * 3ull, X2A_BLOCK), x2a_reads_add(&r, "/a", 0, 0);
    CHECK(r.file_count == 2 && r.count == 5);
    CHECK(x2a_reads_run(&r, 0, 8) == 3 && x2a_reads_run(&r, 0, 2) == 2 && x2a_reads_run(&r, 3, 8) == 1 && x2a_reads_run(&r, 4, 8) == 1);
    CHECK(!strcmp(r.files[r.needs[3].file].path, "/b") && r.needs[3].block == 200 && r.needs[4].block == 3);
}

int main(void) {
    test_text_and_wait();
    test_read_list();
    CHECK(x2a_is_mod_path(w("C:\\Feral\\Users\\Default\\AppData\\Roaming\\mods_lowercase\\268500_lowered/\\908638853\\*.*")));
    CHECK(!x2a_is_mod_path(w("..\\..\\XComGame\\Config\\*.ini")));
    CHECK(x2a_is_localization(w("..\\..\\XComGame\\Localization\\INT\\XComGame.INT")));
    CHECK(!x2a_is_localization(w("..\\..\\XComGame\\Localization\\INT\\XComGame.ini")));
    CHECK(!x2a_is_localization(w("..\\..\\XComGame\\Config\\a.int")) && !x2a_is_localization(w("")));

    x2a_listing l = {0};
    CHECK(x2a_listing_add(&l, w("."), true) && x2a_listing_add(&l, w(".."), true) && l.count == 0);
    CHECK(x2a_listing_add(&l, w("Content"), true) && x2a_listing_add(&l, w("a.upk"), false));
    l.split = l.count;
    CHECK(x2a_listing_add(&l, w("A.UPK"), false) && x2a_listing_add(&l, w("b.upk"), false) && x2a_listing_add(&l, w("Config"), true));
    uint16_t accent[] = {'x', 0xe9, 0};
    CHECK(!x2a_listing_add(&l, accent, false));
    FStringArray files = {0}, dirs = {0}, all = {0}, none = {0};
    x2a_listing_emit(&l, &files, 1, 0, grow), x2a_listing_emit(&l, &dirs, 0, 1, grow);
    x2a_listing_emit(&l, &all, 1, 1, grow), x2a_listing_emit(&l, &none, 0, 0, grow);
    CHECK(files.num == 2 && is(&files.data[0], "a.upk") && is(&files.data[1], "b.upk"));
    CHECK(dirs.num == 2 && is(&dirs.data[0], "Content") && is(&dirs.data[1], "Config") && all.num == 4 && !none.num && !none.data);

    x2a_table t = {0};
    char key[64];
    for (int i = 0; i < 50000; i++) {
        x2a_listing v = {.split = (size_t)i};
        snprintf(key, sizeof key, "path\\%d", i);
        uint16_t *k = w(key);
        CHECK(!x2a_table_get(&t, k) && x2a_table_put(&t, k, &v)->split == (size_t)i);
        free(k);
    }
    for (int i = 0; i < 50000; i++) { snprintf(key, sizeof key, "path\\%d", i); uint16_t *k = w(key); CHECK(x2a_table_get(&t, k)->split == (size_t)i); free(k); }
    CHECK(!x2a_table_get(&t, w("PATH\\1")));

    // The caller loops until the archive holds the requested range, so simulate that and prove it ends.
    for (int k = 0; k < 2000000; k++) {
        int size = 1 + rand() % 900000, offset = rand() % size, count = rand() % (size - offset + 1);
        int from = rand() % size, to = from + rand() % (size - from + 1), ahead = 262144;
        int n = x2a_grow_read(offset, count, size, from, to, false, ahead);
        CHECK(n >= count && offset + n <= size);
        if (from <= offset && offset + count <= to) { CHECK(n == count); continue; }
        int end = offset + (n > 0x7fff ? n : 0x8000);
        if (end > size) end = size;
        int again = x2a_grow_read(offset, count, size, offset, end, false, ahead);
        CHECK(offset + again <= end);
        CHECK(x2a_grow_read(offset, count, size, from, to, true, ahead) == count);
    }

    const char *fill = "struct P { float4 o1 [[ color(1) ]];\n\tfloat4 o2 [[ color(2) ]];\n};\n\toutput.o1 = cb0[20];\n\toutput.o2 = cb0[20];\n\treturn output;";
    char *fixed = x2a_uint_output(fill, 2);
    CHECK(fixed && !strcmp(fixed, "struct P { float4 o1 [[ color(1) ]];\n\tuint4 o2 [[ color(2) ]];\n};\n\toutput.o1 = cb0[20];\n"
                                  "\toutput.o2 = as_type<uint4>(cb0[20]);\n\treturn output;"));
    CHECK(!x2a_uint_output(fill, 0) && !x2a_uint_output("float4 o2 [[ color(2) ]]; output.o2 = a; output.o2.x = b;", 2));
    CHECK(!x2a_uint_output("float4 o2 [[ color(2) ]]; output.o2.x = b;", 2));
    free(fixed);

    pthread_t threads[6];
    for (uintptr_t i = 0; i < 6; i++) pthread_create(&threads[i], NULL, churn, (void *)(i + 1));
    for (int i = 0; i < 6; i++) pthread_join(threads[i], NULL);
    uint8_t *z = x2a_alloc(0, 0);
    CHECK(z);
#ifdef __APPLE__
    test_zone();
    test_reads();
#endif
    puts("PASS");
    return 0;
}
