// Experimental private one-site polling backoff. Original yield and wait predicate remain intact.
#include <errno.h>
#include <inttypes.h>
#include <mach/mach_time.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef XCOM_BACKOFF_FIXTURE
#include <dlfcn.h>
#endif

#define MIN_POLLS 32u
#define POLLS_PER_DELAY 16u
#define BURST_NS UINT64_C(200000)
#define MAX_GAP_NS UINT64_C(100000)
#ifndef XCOM_BACKOFF_REQUEST_NS
#define XCOM_BACKOFF_REQUEST_NS UINT64_C(25000)
#endif
#define REQUEST_NS XCOM_BACKOFF_REQUEST_NS

static uintptr_t pending_site;
static uint64_t burst_ticks, gap_ticks, delay_ticks;
static _Atomic uint64_t target_calls, sleeps, interrupted, elapsed_ticks, max_ticks;
static _Thread_local struct {
    uint64_t start, last;
    unsigned polls, since_delay;
} state;

static uintptr_t identify(void) {
#ifdef XCOM_BACKOFF_FIXTURE
    return (uintptr_t)dlsym(RTLD_MAIN_ONLY, "fixture_pending_return");
#else
    // Fail closed unless the known x86 main image, UUID, text extent, and all relevant bytes match.
    const struct mach_header_64 *h = (const struct mach_header_64 *)_dyld_get_image_header(0);
    if (!h || h->magic != MH_MAGIC_64 || h->cputype != CPU_TYPE_X86_64 ||
        h->filetype != MH_EXECUTE || h->sizeofcmds > 65536 || h->ncmds > 128) return 0;
    static const uint8_t uuid[16] = {0xEA,0xBD,0xC9,0x45,0x92,0x6F,0x3F,0xB5,0x9F,0x13,0x62,0x6D,0xB8,0xFB,0x4E,0xB1};
    static const uint8_t wait_bytes[] = {0x0f,0x57,0xc0,0xe8,0x72,0xe3,0xfb,0xff,0x83,0xbb,0xd0,0,0,0,0,0x75,0xd9};
    static const uint8_t zero_helper[] = {0x55,0x48,0x89,0xe5,0x85,0xff,0x74,0x0c,0x69,0xff,0xe8,0x03,0x00,0x00,0x5d,0xe9,0x2e,0x65,0xaa,0x00,0x5d,0xe9,0x06,0x63,0xaa,0x00};
    bool uuid_ok=false,text_ok=false;
    const uint8_t *cmd=(const uint8_t *)(h+1),*end=cmd+h->sizeofcmds;
    for(uint32_t i=0;i<h->ncmds;i++) {
        if ((size_t)(end-cmd)<sizeof(struct load_command)) return 0;
        const struct load_command *lc=(const struct load_command *)cmd;
        if(lc->cmdsize<sizeof(*lc) || lc->cmdsize>(size_t)(end-cmd))return 0;
        if(lc->cmd==LC_UUID && lc->cmdsize>=sizeof(struct uuid_command))
            uuid_ok=!memcmp(((const struct uuid_command*)lc)->uuid,uuid,16);
        if(lc->cmd==LC_SEGMENT_64 && lc->cmdsize>=sizeof(struct segment_command_64)) {
            const struct segment_command_64 *s=(const struct segment_command_64*)lc;
            if(!strncmp(s->segname,"__TEXT",16) && s->fileoff==0 && s->vmaddr==UINT64_C(0x100000000)
                && s->filesize>=UINT64_C(0x1998a00)+sizeof(zero_helper)
                && s->filesize>=UINT64_C(0x11eb866)+sizeof(wait_bytes))text_ok=true;
        }
        cmd+=lc->cmdsize;
    }
    if(!uuid_ok || !text_ok || cmd!=end)return 0;
    const uint8_t *base=(const uint8_t *)h;
    if(memcmp(base+0x11eb866,wait_bytes,sizeof(wait_bytes)) ||
       memcmp(base+0x1998a00,zero_helper,sizeof(zero_helper)))return 0;
    return (uintptr_t)base+0x11eb86e;
#endif
}

static void reset_state(void) {
    state.start=state.last=0; state.polls=state.since_delay=0;
}
static inline void note_delay(uint64_t elapsed,kern_return_t r) {
    atomic_fetch_add_explicit(&sleeps,1,memory_order_relaxed);
    atomic_fetch_add_explicit(&elapsed_ticks,elapsed,memory_order_relaxed);
    if(r!=KERN_SUCCESS)atomic_fetch_add_explicit(&interrupted,1,memory_order_relaxed);
    uint64_t peak=atomic_load_explicit(&max_ticks,memory_order_relaxed);
    while(elapsed>peak && !atomic_compare_exchange_weak_explicit(&max_ticks,&peak,elapsed,memory_order_relaxed,memory_order_relaxed)) {}
}
__attribute__((noinline))
static int measured_yield(void) {
    uintptr_t pc=(uintptr_t)__builtin_return_address(0);
    int r=sched_yield(), saved=errno;
    if(!pending_site || pc!=pending_site || r!=0) {
        if(pending_site)reset_state();
        errno=saved;return r;
    }
    atomic_fetch_add_explicit(&target_calls,1,memory_order_relaxed);
#ifndef XCOM_BACKOFF_DISABLED
    uint64_t now=mach_absolute_time();
    // This is a burst heuristic, not a claim that we can identify a logical read.
    // Resume the original fast polling after unrelated yields or a >=100us inter-call gap.
    if(!state.last || now-state.last>=gap_ticks || now<state.last) {
        state.start=now;state.polls=0;state.since_delay=0;
    }
    if(state.polls<MIN_POLLS)state.polls++;
    if(state.since_delay<POLLS_PER_DELAY)state.since_delay++;
    if(state.polls>=MIN_POLLS && now-state.start>=burst_ticks && state.since_delay>=POLLS_PER_DELAY) {
        if(now<=UINT64_MAX-delay_ticks) {
            const kern_return_t kr=mach_wait_until(now+delay_ticks); // No cancellation point or retry.
            const uint64_t done=mach_absolute_time();
            note_delay(done-now,kr); // Requested 50us; scheduler may wake later.
            now=done;
        }
        state.since_delay=0;
    }
    state.last=now;
#endif
    errno=saved;return r;
}
#define INTERPOSE(repl,orig) \
 __attribute__((used,section("__DATA,__interpose"))) static const struct {const void *replacement;const void *replacee;} interpose_##orig={(const void*)&repl,(const void*)&orig}
INTERPOSE(measured_yield,sched_yield);

__attribute__((constructor)) static void loaded(void) {
    const int saved=errno;
    mach_timebase_info_data_t info;
    if(mach_timebase_info(&info)==KERN_SUCCESS && info.numer && info.denom) {
        burst_ticks=(BURST_NS*info.denom+info.numer-1)/info.numer;
        gap_ticks=(MAX_GAP_NS*info.denom+info.numer-1)/info.numer;
        delay_ticks=(REQUEST_NS*info.denom+info.numer-1)/info.numer;
        if(burst_ticks && gap_ticks && delay_ticks)pending_site=identify();
    }
    fprintf(stderr,"XCOM_WAIT_BACKOFF %s requested_ns=%" PRIu64 " min_polls=%u\n",pending_site?"active":"inactive",REQUEST_NS,MIN_POLLS);
    errno=saved;
}
__attribute__((destructor)) static void report(void) {
    int saved=errno;
    mach_timebase_info_data_t info={0,0};
    mach_timebase_info(&info);
    #define L(x) atomic_load_explicit(&x,memory_order_relaxed)
    double ns_per_tick=info.denom?(double)info.numer/info.denom:0;
    fprintf(stderr,"XCOM_WAIT_BACKOFF calls=%" PRIu64 " extra_waits=%" PRIu64 " interrupted=%" PRIu64 " actual_wait_ms=%.3f actual_max_us=%.3f\n", L(target_calls), L(sleeps), L(interrupted), L(elapsed_ticks)*ns_per_tick/1.e6,L(max_ticks)*ns_per_tick/1.e3);
    errno=saved;
}
