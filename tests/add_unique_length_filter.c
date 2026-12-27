#include <assert.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
typedef struct{uint64_t ptr;uint32_t count,capacity;} Entry;
extern int length_original(uint32_t,uint32_t),length_candidate(uint32_t,uint32_t);
extern uint64_t scan_original(const Entry*,size_t,uint32_t),scan_candidate(const Entry*,size_t,uint32_t);
static volatile uint64_t sink;
static uint32_t state=0x96bea023;
static uint32_t rnd(void){state^=state<<13;state^=state>>17;state^=state<<5;return state;}
static int oracle(uint32_t a,uint32_t b){return (a?a-1:0)==(b?b-1:0);}
static void pair(uint32_t a,uint32_t b){int expect=oracle(a,b);assert(length_original(a,b)==expect&&length_candidate(a,b)==expect);}
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec/1e9;}
int main(void){
 const uint32_t edges[]={0,1,2,3,UINT32_MAX,UINT32_MAX-1,0x80000000,0x7fffffff,0x80000001};
 unsigned long long pairs=0;
 for(unsigned i=0;i<sizeof(edges)/sizeof(*edges);i++)for(unsigned j=0;j<sizeof(edges)/sizeof(*edges);j++){pair(edges[i],edges[j]);pairs++;}
 for(uint32_t a=0;a<1024;a++)for(uint32_t b=0;b<1024;b++){pair(a,b);pairs++;}
 for(unsigned i=0;i<1000000;i++){uint32_t a=rnd(),b=rnd();pair(a,b);pair(a,a);pair(a,a^1);pairs+=3;}
 size_t page=(size_t)sysconf(_SC_PAGESIZE);char *p=mmap(NULL,page*2,PROT_READ|PROT_WRITE,MAP_ANON|MAP_PRIVATE,-1,0);assert(p!=MAP_FAILED);
 assert(!mprotect(p+page,page,PROT_NONE));Entry *last=(Entry*)(p+page)-1;last->count=2;
 assert(scan_candidate(last,1,2)==1&&scan_original(last,1,2)==1&&scan_candidate(last,0,2)==0);assert(!munmap(p,page*2));
 size_t n=65536;Entry *a=calloc(n,sizeof(*a));assert(a);
 for(unsigned scenario=0;scenario<4;scenario++){
  for(size_t i=0;i<n;i++)a[i].count=scenario==0?3+rnd()%63:scenario==1?((rnd()%2)?17:3+rnd()%63):scenario==2?17:rnd()%2;
  uint32_t query=scenario==3?0:17;uint64_t count=0;for(size_t i=0;i<n;i++)count+=oracle(query,a[i].count);
  assert(scan_original(a,n,query)==count&&scan_candidate(a,n,query)==count);
  for(unsigned t=0;t<3;t++){
   double start=now();for(unsigned i=0;i<150;i++)sink=scan_original(a,n,query);double mid=now();for(unsigned i=0;i<150;i++)sink=scan_candidate(a,n,query);double end=now();
   printf("scenario=%u trial=%u matches=%"PRIu64"/%zu original=%.6f candidate=%.6f ratio=%.4f\n",scenario,t,count,n,mid-start,end-mid,(end-mid)/(mid-start));
  }
 }
 free(a);printf("PASS %llu pair vectors and exact ordered scan counts, guard page, zero-count\n",pairs);return 0;
}
