#include <assert.h>
#include <errno.h>
#include <inttypes.h>
#include <malloc/malloc.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
extern void *original_alloc(size_t,size_t), *candidate_alloc(size_t,size_t);
typedef void *(*alloc_fn)(size_t,size_t);
static uint64_t rng(uint64_t *x){*x^=*x<<13;*x^=*x>>7;*x^=*x<<17;return *x;}
static double now(void){return clock_gettime_nsec_np(CLOCK_UPTIME_RAW)*1e-9;}
static int check(size_t n,size_t a){
  errno=EDOM;void *x=original_alloc(n,a);int e=errno;
  errno=EDOM;void *y=candidate_alloc(n,a);int f=errno;
  if (!!x!=!!y || e!=f){fprintf(stderr,"mismatch size=%zu align=%zu success=%d/%d errno=%d/%d\n",n,a,!!x,!!y,e,f);free(x);free(y);return 0;}
  if(y){size_t al=a<8?8:a; if((uintptr_t)y%al || malloc_size(y)<n){fprintf(stderr,"alignment/size mismatch\n");return 0;}
    if(n){memset(y,0x5a,n); ((volatile unsigned char*)y)[n-1]=0xab;}
  }
  free(x);free(y);return 1;
}
static void *stress(void *arg){uint64_t x=(uintptr_t)arg+1;void *slots[128]={0};
 for(unsigned i=0;i<30000;++i){unsigned k=(unsigned)(rng(&x)%128);free(slots[k]);size_t n=(size_t)(rng(&x)%4096)+1;size_t a=8UL<<(rng(&x)%5);
 errno=EDOM;slots[k]=candidate_alloc(n,a);assert(slots[k]&&errno==EDOM&&(uintptr_t)slots[k]%a==0);memset(slots[k],(unsigned char)i,n);}
 for(int i=0;i<128;i++)free(slots[i]);return NULL;
}
static double bench(alloc_fn fn, unsigned mode){
 uint64_t x=0x1234567;void *slots[1024]={0};double t=now();
 for(unsigned i=0;i<500000;i++){unsigned k=i%1024;free(slots[k]);size_t n=(size_t)(rng(&x)%512)+1;size_t a=mode?((i%8)?8:32):8;slots[k]=fn(n,a);assert(slots[k]);((volatile char*)slots[k])[0]=0;}
 for(int i=0;i<1024;i++)free(slots[i]);return now()-t;
}
int main(void){
 size_t sizes[]={0,1,2,7,8,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,1023,1024,4095,4096,16384,65536};
 size_t aligns[]={0,1,2,3,4,7,8,9,12,15,16,17,24,31,32,64,128,256,4096};
 unsigned cases=0;for(size_t i=0;i<sizeof(sizes)/sizeof(*sizes);i++)for(size_t j=0;j<sizeof(aligns)/sizeof(*aligns);j++){if(!check(sizes[i],aligns[j]))return 1;cases++;}
 // A huge size deterministically fails without allocating or writing pages.
 if(!check(SIZE_MAX,8)||!check(SIZE_MAX,16)||!check(SIZE_MAX,32))return 1;
 pthread_t workers[4];for(uintptr_t i=0;i<4;i++)assert(!pthread_create(&workers[i],NULL,stress,(void*)i));for(int i=0;i<4;i++)pthread_join(workers[i],NULL);
 printf("PASS %u alignment/size/errno cases, 3 impossible requests, 120000 concurrent allocations\n",cases);
 for(unsigned mode=0;mode<2;mode++)for(int i=0;i<5;i++){double a,b;if(i%2){b=bench(candidate_alloc,mode);a=bench(original_alloc,mode);}else{a=bench(original_alloc,mode);b=bench(candidate_alloc,mode);}printf("mode=%u run=%d original_ms=%.3f candidate_ms=%.3f ratio=%.3f\n",mode,i,1000*a,1000*b,b/a);}
}
