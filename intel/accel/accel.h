// Engine-independent parts of the accelerator, kept separate so they can be tested off the game.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct { uint16_t *data; int32_t num, max; } FString;       // num counts the terminator
typedef struct { FString *data; int32_t num, max; } FStringArray;

typedef struct { uint16_t *name; uint32_t length; bool dir; } x2a_entry;
typedef struct {
    x2a_entry *entries;
    size_t count, room;
    size_t split;  // entries before this came from the first folder and are never treated as duplicates
} x2a_listing;

typedef struct { uint16_t *key; uint64_t hash; x2a_listing value; } x2a_slot;
typedef struct { x2a_slot **slots; size_t room, count; } x2a_table;

typedef struct { uint64_t start, last; unsigned polls; } x2a_spin;  // nanoseconds

// Which megabytes of which files were read, in the order they were first needed.
#define X2A_BLOCK (1u << 20)
typedef struct { char *path; uint64_t hash; uint8_t *seen; uint32_t blocks; } x2a_file;
typedef struct { uint32_t file, block; } x2a_need;
typedef struct { x2a_file *files; uint32_t file_count, file_room; x2a_need *needs; uint32_t count, room; } x2a_reads;

void *x2a_alloc(uint32_t size, uint32_t align);
void *x2a_resize(void *p, uint32_t size, uint32_t align);
bool x2a_zone_register(void);  // macOS only; false if the system does not recognise our memory afterwards
bool x2a_is_mod_path(const uint16_t *path);
bool x2a_is_localization(const uint16_t *path);
bool x2a_listing_add(x2a_listing *l, const uint16_t *name, bool dir);  // false: name needs the original routine
void x2a_listing_clear(x2a_listing *l);
void x2a_listing_emit(const x2a_listing *l, FStringArray *out, int files, int dirs, void *(*resize)(void *, uint32_t));
x2a_listing *x2a_table_get(x2a_table *t, const uint16_t *key);
x2a_listing *x2a_table_put(x2a_table *t, const uint16_t *key, x2a_listing *value);  // takes ownership of value
int x2a_grow_read(int offset, int count, int size, int from, int to, bool compressed, int ahead);
size_t x2a_fread(void *into, size_t size, size_t count, FILE *f, uint64_t *direct);
void x2a_reads_add(x2a_reads *r, const char *path, uint64_t offset, uint64_t size);
uint32_t x2a_reads_run(const x2a_reads *r, uint32_t from, uint32_t most);  // how many needs from here are one unbroken range
char *x2a_uint_output(const char *source, int target);  // caller frees; NULL if the shader has another form
int x2a_fold(int c, int (*system)(int));
bool x2a_should_pause(x2a_spin *s, uint64_t now);
