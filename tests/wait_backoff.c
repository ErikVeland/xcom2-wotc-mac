#include <assert.h>
#include <errno.h>
#include <inttypes.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <string.h>
#define THREADS 3
#define REP 30
#define MODES 5
int fixture_pending_yield(void);
int fixture_unrelated_yield(void);
static const uint64_t delays_us[MODES]={5,50,200,1000,5000};
static mach_timebase_info_data_t tb;
static uint64_t ticks(uint64_t us){return (us*1000*tb.denom+tb.numer-1)/tb.numer;}
static double usec(uint64_t t){return (double)t*tb.numer/tb.denom/1000;}
static double usage(void){
    struct rusage r; assert(!getrusage(RUSAGE_SELF,&r));
    return r.ru_utime.tv_sec+r.ru_stime.tv_sec+(r.ru_utime.tv_usec+r.ru_stime.tv_usec)/1.e6;
}
struct work {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    unsigned seq;
    _Atomic int pending;
    uint64_t done, payload;
    unsigned mode;
    double latency[MODES][REP];
    uint64_t polls[MODES];
};
static void *produce(void *arg) {
    struct work *w=arg;
    for(unsigned i=1;i<=MODES*REP;i++) {
        assert(!pthread_mutex_lock(&w->mu));
        while(w->seq!=i)assert(!pthread_cond_wait(&w->cv,&w->mu));
        uint64_t d=delays_us[w->mode];
        assert(!pthread_mutex_unlock(&w->mu));
        uint64_t end=mach_absolute_time()+ticks(d);
        while(mach_absolute_time()<end) mach_wait_until(end);
        w->payload=UINT64_C(0x9e3779b97f4a7c15)*i;
        w->done=mach_absolute_time();
        atomic_store_explicit(&w->pending,0,memory_order_release);
    }
    return NULL;
}
static void *consume(void *arg){
    struct work *w=arg;
    for (unsigned i=1;i<=MODES*REP;i++) {
        unsigned mode=(i-1)%MODES, idx=(i-1)/MODES;
        assert(!pthread_mutex_lock(&w->mu));
        w->mode=mode;w->seq=i;
        atomic_store_explicit(&w->pending,1,memory_order_relaxed);
        assert(!pthread_cond_signal(&w->cv));
        assert(!pthread_mutex_unlock(&w->mu));
        // Mirror the original predicate; no fake completion, data copied only after acquire.
        while(atomic_load_explicit(&w->pending,memory_order_acquire)) {
            errno=E2BIG;
            int r=fixture_pending_yield();
            assert(r==0 && errno==E2BIG);
            ++w->polls[mode];
        }
        uint64_t seen=mach_absolute_time();
        assert(w->payload==UINT64_C(0x9e3779b97f4a7c15)*i && seen>=w->done);
        w->latency[mode][idx]=usec(seen-w->done);
        // Demonstrate non-targeted call path doesn't opt into delay.
        errno=E2BIG;assert(fixture_unrelated_yield()==0 && errno==E2BIG);
    }
    return NULL;
}
static int cmp(const void *a,const void *b){return (*(double*)a>*(double*)b)-(*(double*)a<*(double*)b);}
int main(void){
    assert(mach_timebase_info(&tb)==0);
    struct work work[THREADS];memset(work,0,sizeof(work));
    // Unknown caller deliberately many calls. Dylib must record zero sleeps at those addresses.
    for(unsigned i=0;i<5000;i++){errno=E2BIG;assert(fixture_unrelated_yield()==0 && errno==E2BIG);}
    uint64_t start=mach_absolute_time(); double cpu=usage();
    pthread_t p[THREADS],c[THREADS];
    for(unsigned i=0;i<THREADS;i++){
        assert(!pthread_mutex_init(&work[i].mu,NULL));
        assert(!pthread_cond_init(&work[i].cv,NULL));
        assert(!pthread_create(&p[i],NULL,produce,&work[i]));
        assert(!pthread_create(&c[i],NULL,consume,&work[i]));
    }
    for(unsigned i=0;i<THREADS;i++){
        assert(!pthread_join(c[i],NULL));assert(!pthread_join(p[i],NULL));
        pthread_mutex_destroy(&work[i].mu);pthread_cond_destroy(&work[i].cv);
    }
    const double elapsed=usec(mach_absolute_time()-start)/1.e6;cpu=usage()-cpu;
    uint64_t total_polls=0;
    for(unsigned m=0;m<MODES;m++){
        double a[THREADS*REP];uint64_t polls=0;
        for(unsigned i=0;i<THREADS;i++){
            memcpy(a+i*REP,work[i].latency[m],REP*sizeof(double));
            polls+=work[i].polls[m];
        }
        total_polls+=polls;qsort(a,THREADS*REP,sizeof(double),cmp);
        printf("delay_us=%" PRIu64 " polls=%" PRIu64 " p50_completion_us=%.3f p95_completion_us=%.3f max_completion_us=%.3f\n",delays_us[m],polls,a[THREADS*REP/2],a[(THREADS*REP*95+99)/100-1],a[THREADS*REP-1]);
    }
    printf("PASS completions=%u total_polls=%" PRIu64 " elapsed_s=%.6f cpu_s=%.6f\n",THREADS*REP*MODES,total_polls,elapsed,cpu);
}
