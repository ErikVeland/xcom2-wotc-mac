#include <assert.h>
#include <errno.h>
#include <locale.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
extern int __tolower(int);
int original_compare(const uint16_t *,const uint16_t *);
int candidate_compare(const uint16_t *,const uint16_t *);
static _Thread_local uint64_t count;
static uint16_t load(const uint16_t *p){uint16_t v;memcpy(&v,p,2);return v;}
static int oracle(const uint16_t *a,const uint16_t *b){
 while(1){uint16_t x=load(a),y=load(b);
  if(!x||!y)return (int)x-y;
  uint16_t f=(uint16_t)__tolower(x),g=(uint16_t)__tolower(y);
  if(f!=g)return (int)x-y;
  a++;b++;
 }
}
static void equal(const uint16_t *a,const uint16_t *b){
 errno=E2BIG;int x=oracle(a,b),e0=errno;
 errno=E2BIG;int y=original_compare(a,b),e1=errno;
 errno=E2BIG;int z=candidate_compare(a,b),e2=errno;
 assert(x==y&&y==z&&e0==e1&&e1==e2);
 count++;
}
static uint64_t next(uint64_t *s){*s^=*s<<13;*s^=*s>>7;*s^=*s<<17;return *s;}
static void random_tests(unsigned n,uint64_t seed){
 uint16_t a[130],b[130];
 for(unsigned i=0;i<n;i++){
  unsigned x=next(&seed)%128,y=next(&seed)%128;
  unsigned mode=i%4;
  for(unsigned j=0;j<x;j++){
   a[j]=(uint16_t)(1+next(&seed)%(mode==0?127:65535));
  }a[x]=0;
  for(unsigned j=0;j<y;j++){
   if(j<x && mode!=3)b[j]=a[j];
   else b[j]=(uint16_t)(1+next(&seed)%65535);
  }b[y]=0;
  if(mode==1 && x && y){unsigned j=(unsigned)(next(&seed)%((x<y)?x:y));b[j]^=32u;if(!b[j])b[j]=1;}
  equal(a,b);
 }
}
static const char *selected[]={"C","en_US.UTF-8","tr_TR.UTF-8","nb_NO.UTF-8","ja_JP.UTF-8","zh_CN.UTF-8","el_GR.UTF-8","de_DE.UTF-8"};
static void *worker(void *p){
 unsigned i=(unsigned)(uintptr_t)p;locale_t l=newlocale(LC_CTYPE_MASK,selected[i],NULL);assert(l);
 locale_t old=uselocale(l);random_tests(10000,UINT64_C(0x519e)+i);uselocale(old);freelocale(l);
 return (void*)(uintptr_t)count;
}
static void guard_pages(void){
 size_t n=(size_t)sysconf(_SC_PAGESIZE);
 char *ma=mmap(NULL,2*n,PROT_READ|PROT_WRITE,MAP_ANON|MAP_PRIVATE,-1,0),*mb=mmap(NULL,2*n,PROT_READ|PROT_WRITE,MAP_ANON|MAP_PRIVATE,-1,0);
 assert(ma!=MAP_FAILED&&mb!=MAP_FAILED);
 assert(!mprotect(ma+n,n,PROT_NONE)&&!mprotect(mb+n,n,PROT_NONE));
 uint16_t *a=(uint16_t*)(ma+n-4),*b=(uint16_t*)(mb+n-4);a[0]='I';a[1]=0;b[0]='I';b[1]=0;equal(a,b);b[0]='i';equal(a,b);equal(a+1,b+1);
 // Mismatch as last readable code unit: neither implementation reads later units.
 a[1]='X';b[1]='Y';equal(a,b);
 assert(!munmap(ma,2*n)&&!munmap(mb,2*n));
}
static volatile int64_t result;
static double bench(int(*fn)(const uint16_t*,const uint16_t*),const uint16_t *a,const uint16_t*b,unsigned n){
 mach_timebase_info_data_t tb;assert(!mach_timebase_info(&tb));
 uint64_t t=mach_absolute_time();int64_t r=0;for(unsigned i=0;i<n;i++)r+=fn(a,b);result=r;
 return (double)(mach_absolute_time()-t)*tb.numer/tb.denom/1e6;
}
int main(int argc,char **argv){
 // Verify actual imported lower maps are pure with respect to errno for equal ASCII
 // in every installed locale, including locale-specific case distinctions.
 unsigned installed=0;char name[128];
 if(argc>1){FILE *f=fopen(argv[1],"r");assert(f);
  while(fgets(name,sizeof(name),f)){
   name[strcspn(name,"\r\n")]=0;if(!*name)continue;
   locale_t l=newlocale(LC_CTYPE_MASK,name,NULL);if(!l)continue;locale_t old=uselocale(l);installed++;
   for(unsigned x=1;x<128;x++){
    errno=E2BIG;int y=__tolower(x);assert(errno==E2BIG);
    errno=E2BIG;assert(y==__tolower(x)&&errno==E2BIG);
    uint16_t a[3]={(uint16_t)x,1,0},b[3]={(uint16_t)x,2,0};equal(a,b);equal(a,a);
   }
   uselocale(old);freelocale(l);
  }fclose(f);
 }
 assert(installed>0);
 for(unsigned lidx=0;lidx<sizeof(selected)/sizeof(selected[0]);lidx++){
  locale_t l=newlocale(LC_CTYPE_MASK,selected[lidx],NULL);assert(l);locale_t old=uselocale(l);
  for(unsigned a=0;a<128;a++)for(unsigned b=0;b<128;b++){
   uint16_t x[2]={(uint16_t)a,0},y[2]={(uint16_t)b,0};equal(x,y);
  }
  for(unsigned i=0;i<=65535;i++){
   uint16_t a[3]={(uint16_t)i,'x',0},b[3]={(uint16_t)i,'y',0};equal(a,b);
   b[0]=(uint16_t)(i^32u);equal(a,b);
  }
  random_tests(3000,UINT64_C(0x9187)+lidx);uselocale(old);freelocale(l);
 }
 guard_pages();
 // Unaligned addresses also remain valid on x86.
 char ua[32]={0},ub[32]={0};uint16_t sample[]={0x0041,0x0061,0x1234,0};memcpy(ua+1,sample,sizeof(sample));memcpy(ub+1,sample,sizeof(sample));equal((const uint16_t*)(ua+1),(const uint16_t*)(ub+1));
 pthread_t threads[4];uint64_t total=count;for(unsigned i=0;i<4;i++)assert(!pthread_create(&threads[i],NULL,worker,(void*)(uintptr_t)i));
 for(unsigned i=0;i<4;i++){void *r;assert(!pthread_join(threads[i],&r));total+=(uintptr_t)r;}
 printf("PASS comparisons=%llu available_locales=%u exact raw result/errno/nonASCII/NUL/guard-page/unaligned/concurrent\n",(unsigned long long)total,installed);
 uint16_t a[96],b[96];for(unsigned j=0;j<80;j++)a[j]=b[j]=(uint16_t)('a'+j%26);a[80]=b[80]=0;
 for(unsigned m=0;m<3;m++){
  if(m==1)b[79]='Z';if(m==2)for(unsigned j=0;j<80;j++)b[j]=(uint16_t)('A'+j%26);
  int expected=original_compare(a,b);assert(candidate_compare(a,b)==expected);
  for(unsigned i=0;i<3;i++){
   double old=bench(original_compare,a,b,80000),fast=bench(candidate_compare,a,b,80000);
   printf("scenario=%u original_ms=%.3f candidate_ms=%.3f ratio=%.3f result=%d\n",m,old,fast,fast/old,expected);
  }
 }
}
