// Semantics fixture, not a game patch: direct ASCII path delimiter search.
#include <CoreFoundation/CoreFoundation.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <errno.h>
#include <sys/mman.h>
#include <unistd.h>
static volatile intptr_t sink;
static int64_t old_search(const UniChar *s,UniChar ch) {
 // Mirrors constructor/mutable-copy/full-range reverse search, not proprietary code.
 if(!s)return -1;CFIndex n=0;while(s[n])n++;
 CFStringRef a=CFStringCreateWithBytes(NULL,(const UInt8*)s,n*2,kCFStringEncodingUnicode,false);
 CFStringRef b=CFStringCreateWithBytes(NULL,(const UInt8*)&ch,2,kCFStringEncodingUnicode,false);
 if(!a||!b){if(a)CFRelease(a);if(b)CFRelease(b);return -1;}
 CFMutableStringRef x=CFStringCreateMutableCopy(NULL,0,a),y=CFStringCreateMutableCopy(NULL,0,b);
 CFRelease(a);CFRelease(b);
 CFRange found;Boolean ok=CFStringFindWithOptions(x,y,CFRangeMake(0,CFStringGetLength(x)),5,&found);
 CFRelease(x);CFRelease(y);return ok?found.location:-1;
}
static int64_t direct(const UniChar *s,UniChar ch) {
 if(!s||!(ch=='.'||ch=='/'||ch=='\\'))return old_search(s,ch);
 int64_t last=-1;
 for(int64_t i=0;i<4096;i++){
  UniChar c=s[i];if(!c)return last;
  if(c>127)return old_search(s,ch);
  if(c==ch)last=i;
 }
 return old_search(s,ch);
}
static uint64_t state=0x45a66d7e8badff01ULL;
static uint32_t rnd(void){state^=state<<13;state^=state>>7;state^=state<<17;return (uint32_t)state;}
static double seconds(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec/1e9;}
int main(void){
 UniChar s[4098];const UniChar delimiters[]={'.','/','\\'};
 unsigned cases=0;
 for(unsigned a=1;a<128;a++)for(unsigned b=1;b<128;b++){
  s[0]=a;s[1]=b;s[2]=0;for(unsigned k=0;k<3;k++){assert(direct(s,delimiters[k])==old_search(s,delimiters[k]));cases++;}
 }
 for(unsigned j=0;j<50000;j++){
  unsigned n=rnd()%257;for(unsigned i=0;i<n;i++)s[i]=1+(rnd()%127);s[n]=0;
  UniChar ch=delimiters[rnd()%3];assert(direct(s,ch)==old_search(s,ch));cases++;
 }
 const UniChar unicode[]={0xfeff,0xff0e,0x00e9,0xd83d,0xde00,'/','a',0};
 for(unsigned k=0;k<3;k++){assert(direct(unicode,delimiters[k])==old_search(unicode,delimiters[k]));cases++;}
 for(unsigned i=0;i<4097;i++)s[i]='a';s[4095]='/';s[4097]=0;
 assert(direct(s,'/')==old_search(s,'/'));cases++;
 size_t ps=(size_t)sysconf(_SC_PAGESIZE);
 char* mem=mmap(NULL,2*ps,PROT_READ|PROT_WRITE,MAP_ANON|MAP_PRIVATE,-1,0);assert(mem!=MAP_FAILED);assert(!mprotect(mem+ps,ps,PROT_NONE));
 UniChar* tail=(UniChar*)(mem+ps)-4;tail[0]='a';tail[1]='/';tail[2]='b';tail[3]=0;
 assert(direct(tail,'/')==old_search(tail,'/'));cases++;assert(!munmap(mem,2*ps));
 assert(direct(NULL,'/')==old_search(NULL,'/'));
 for(unsigned i=0;i<128;i++)s[i]=i%13==0?'/':'a'+i%26;s[128]=0;
 for(unsigned t=0;t<3;t++){
  double a=seconds();for(unsigned i=0;i<50000;i++)sink=old_search(s,'/');double b=seconds();
  for(unsigned i=0;i<50000;i++)sink=direct(s,'/');double c=seconds();
  printf("trial=%u old=%.6f direct=%.6f ratio=%.4f\n",t,b-a,c-b,(c-b)/(b-a));
 }
 printf("PASS %u differential ASCII and fallback cases, including guard-page terminator\n",cases);
}
