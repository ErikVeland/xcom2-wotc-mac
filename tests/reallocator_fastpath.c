#include <assert.h>
#include <errno.h>
#include <malloc/malloc.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
extern void *original_resize(void*,size_t,size_t), *candidate_resize(void*,size_t,size_t);
typedef void *(*resize_fn)(void*,size_t,size_t);
static uint64_t rng(uint64_t *x){*x^=*x<<13;*x^=*x>>7;*x^=*x<<17;return *x;}
static double now(void){return clock_gettime_nsec_np(CLOCK_UPTIME_RAW)*1e-9;}
static unsigned char byte_at(size_t n){return(unsigned char)(n*131u+17u);}
static int same(size_t old,size_t n,size_t a){
 void *x=NULL,*y=NULL;assert(!posix_memalign(&x,32,old)&&!posix_memalign(&y,32,old));
 size_t ax=malloc_size(x),ay=malloc_size(y); if(ax!=ay) {free(x);free(y);return 0;}
 // Check all allocator-reported usable bytes that the existing code copies.
 for(size_t i=0;i<ax;i++){((unsigned char*)x)[i]=byte_at(i);((unsigned char*)y)[i]=byte_at(i);}
 errno=EDOM;void *u=original_resize(x,n,a);int e=errno;
 errno=EDOM;void *v=candidate_resize(y,n,a);int f=errno;
 if(!!u!=!!v||e!=f){fprintf(stderr,"mismatch old=%zu new=%zu alignment=%zu return=%d/%d errno=%d/%d\n",old,n,a,!!u,!!v,e,f);free(u);free(v);return 0;}
 if(v){size_t al=a<8?8:a,m=ax<n?ax:n;if((uintptr_t)v%al||malloc_size(v)<n){fprintf(stderr,"alignment/size mismatch\n");return 0;}
  for(size_t i=0;i<m;i++)if(((unsigned char*)u)[i]!=((unsigned char*)v)[i]||((unsigned char*)v)[i]!=byte_at(i)){fprintf(stderr,"data mismatch old=%zu new=%zu align=%zu i=%zu\n",old,n,a,i);return 0;}
 }
 free(u);free(v);return 1;
}
static void *stress(void *arg){uint64_t x=(uintptr_t)arg+1;void *slots[64]={0};size_t lengths[64]={0};
 for(unsigned i=0;i<20000;i++){unsigned k=(unsigned)(rng(&x)%64);size_t n=(size_t)(rng(&x)%8192)+1;size_t a=8UL<<(rng(&x)%4);
 errno=EDOM;void *p=candidate_resize(slots[k],n,a);assert(p&&errno==EDOM&&(uintptr_t)p%a==0);
 for(size_t j=0;j<(lengths[k]<n?lengths[k]:n);j++)assert(((unsigned char*)p)[j]==byte_at(j));
 for(size_t j=0;j<n;j++)((unsigned char*)p)[j]=byte_at(j);slots[k]=p;lengths[k]=n;
 }
 for(int i=0;i<64;i++)free(slots[i]);return NULL;
}
static double bench(resize_fn fn,unsigned mode){
 uint64_t x=0x23456789;void *slots[128]={0};size_t bytes[128]={0};double t=now();
 for(unsigned i=0;i<200000;++i){unsigned k=i%128; size_t n;
  if(mode==0) n=(size_t)(rng(&x)%2048)+1;else if(mode==1)n=bytes[k]+16;else n=(size_t)(rng(&x)%65536)+1;
  size_t a=mode==2&&i%8==0?32:8;slots[k]=fn(slots[k],n,a);assert(slots[k]);((volatile unsigned char*)slots[k])[n-1]=42;bytes[k]=n;
  if(mode==1&&n>=16384){free(slots[k]);slots[k]=NULL;bytes[k]=0;}
 }
 for(int i=0;i<128;i++)free(slots[i]);return now()-t;
}
int main(void){
 const size_t sizes[]={0,1,2,7,8,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,1023,1024,4095,4096,16384,65536};
 const size_t aligns[]={0,1,2,8,9,12,15,16,17,24,31,32,64,128,256,4096};
 unsigned cases=0;for(size_t i=0;i<sizeof(sizes)/sizeof(*sizes);i++)for(size_t j=0;j<sizeof(sizes)/sizeof(*sizes);j++)for(size_t k=0;k<sizeof(aligns)/sizeof(*aligns);k++){if(!same(sizes[i],sizes[j],aligns[k]))return 1;cases++;}
 if(!same(64,SIZE_MAX,8)||!same(64,SIZE_MAX,16)||!same(64,SIZE_MAX,32))return 1;
 for(int i=0;i<19;i++){errno=EDOM;void *a=original_resize(NULL,(size_t)i,8);int e=errno;errno=EDOM;void *b=candidate_resize(NULL,(size_t)i,8);assert(!!a==!!b&&errno==e);free(a);free(b);}
 pthread_t workers[4];for(uintptr_t i=0;i<4;i++)assert(!pthread_create(&workers[i],NULL,stress,(void*)i));for(int i=0;i<4;i++)pthread_join(workers[i],NULL);
 printf("PASS %u full usable byte, realloc alignment, zero-size and errno cases; 3 failed growths; 19 null inputs; 80000 concurrent allocations\n",cases);
 for(unsigned mode=0;mode<3;mode++)for(int i=0;i<5;i++){double a,b;if(i%2){b=bench(candidate_resize,mode);a=bench(original_resize,mode);}else{a=bench(original_resize,mode);b=bench(candidate_resize,mode);}printf("mode=%u run=%d original_ms=%.3f candidate_ms=%.3f ratio=%.3f\n",mode,i,1000*a,1000*b,b/a);}
}
