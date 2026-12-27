// Opt-in diagnostic for private local test executable, never changes OS call results.
#include <sys/stat.h>
#include <sched.h>
#include <stdint.h>
#include <stdatomic.h>
#include <errno.h>
#include <stdio.h>
#include <time.h>
#include <string.h>
#include <unistd.h>
#include <inttypes.h>
#include <mach-o/dyld.h>
#define CAPACITY 32768u
static _Atomic uint64_t calls, failures, repeats, distinct, dropped, yields, yield_failures;
static _Atomic uint64_t stat_ns, yield_ns;
static _Atomic uint64_t table[CAPACITY];
static _Atomic uint64_t wait_a, wait_b, engine_stat;
static uint64_t now(void) {
 struct timespec t; clock_gettime(CLOCK_MONOTONIC_RAW, &t);
 return (uint64_t)t.tv_sec * 1000000000ULL + t.tv_nsec;
}
static uint64_t hash_path(const char *p) {
 uint64_t x=UINT64_C(14695981039346656037);
 if (!p) return 0;
 // Only called after successful stat, so the pointer was accepted by the kernel.
 for (size_t i=0;i<4096;i++) { unsigned char b=p[i]; x=(x^b)*UINT64_C(1099511628211); if (!b) return x?x:1; }
 return 0;
}
static void count_path(const char *p) {
 uint64_t key=hash_path(p);
 if (!key) { atomic_fetch_add_explicit(&dropped,1,memory_order_relaxed); return; }
 unsigned start=(unsigned)key&(CAPACITY-1);
 for (unsigned i=0;i<64;i++) {
  _Atomic uint64_t *slot=&table[(start+i)&(CAPACITY-1)];
  uint64_t have=atomic_load_explicit(slot,memory_order_relaxed);
  if (have==key) { atomic_fetch_add_explicit(&repeats,1,memory_order_relaxed);return; }
  if (!have) {
   if (atomic_compare_exchange_strong_explicit(slot,&have,key,memory_order_relaxed,memory_order_relaxed)) {
    atomic_fetch_add_explicit(&distinct,1,memory_order_relaxed);return;
   }
   if (have==key) { atomic_fetch_add_explicit(&repeats,1,memory_order_relaxed);return; }
  }
 }
 atomic_fetch_add_explicit(&dropped,1,memory_order_relaxed);
}
static int measured_stat(const char *p, struct stat *s) {
 int before=errno; uint64_t t=now();errno=before;
 int r=stat(p,s);int saved=errno;uint64_t elapsed=now()-t;
 atomic_fetch_add_explicit(&calls,1,memory_order_relaxed);
 atomic_fetch_add_explicit(&stat_ns,elapsed,memory_order_relaxed);
 uintptr_t pc=(uintptr_t)__builtin_return_address(0), base=(uintptr_t)_dyld_get_image_header(0);
 if (pc>=base && pc-base==0x140c5ed) atomic_fetch_add_explicit(&engine_stat,1,memory_order_relaxed);
 if (r) atomic_fetch_add_explicit(&failures,1,memory_order_relaxed);
 else count_path(p);
 errno=saved;return r;
}
static int measured_yield(void) {
 int before=errno;uint64_t t=now();errno=before;
 int r=sched_yield();int saved=errno;uint64_t elapsed=now()-t;
 atomic_fetch_add_explicit(&yields,1,memory_order_relaxed);
 atomic_fetch_add_explicit(&yield_ns,elapsed,memory_order_relaxed);
 if (r) atomic_fetch_add_explicit(&yield_failures,1,memory_order_relaxed);
 // Only distinguish the two pinned engine return addresses; no addresses emitted.
 uintptr_t pc=(uintptr_t)__builtin_return_address(0);
 uintptr_t base=(uintptr_t)_dyld_get_image_header(0);
 if (pc>=base) {
  uintptr_t off=pc-base;
  if(off==0x11eb818) atomic_fetch_add_explicit(&wait_a,1,memory_order_relaxed);
  if(off==0x11eb86e) atomic_fetch_add_explicit(&wait_b,1,memory_order_relaxed);
 }
 errno=saved;return r;
}
#define INTERPOSE(repl,orig) \
 __attribute__((used,section("__DATA,__interpose"))) static const struct {const void *replacement;const void *replacee;} interpose_##orig={(const void*)&repl,(const void*)&orig}
INTERPOSE(measured_stat,stat);
INTERPOSE(measured_yield,sched_yield);
__attribute__((constructor)) static void loaded(void) { int saved=errno; fputs("XCOM_IO_COUNTERS active\n", stderr);errno=saved; }
__attribute__((destructor)) static void report(void) {
 int saved=errno;
 #define L(x) atomic_load_explicit(&x,memory_order_relaxed)
 fprintf(stderr,"XCOM_IO_COUNTERS stat=%" PRIu64 " failed=%" PRIu64 " repeated_success=%" PRIu64 " distinct_success_hashes=%" PRIu64 " dropped=%" PRIu64 " stat_ns=%" PRIu64 " yields=%" PRIu64 " yield_failures=%" PRIu64 " yield_ns=%" PRIu64 " engine_stat=%" PRIu64 " engine_wait_a=%" PRIu64 " engine_wait_b=%" PRIu64 "\n",
 L(calls),L(failures),L(repeats),L(distinct),L(dropped),L(stat_ns),L(yields),L(yield_failures),L(yield_ns),L(engine_stat),L(wait_a),L(wait_b));
 errno=saved;
}

