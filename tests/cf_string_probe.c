#include <CoreFoundation/CoreFoundation.h>
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <pthread.h>
#include <stdint.h>
typedef CFStringRef (*creator)(CFAllocatorRef,const UInt8*,CFIndex,CFStringEncoding,Boolean);
extern CFStringRef fixture_create(CFAllocatorRef,const UInt8*,CFIndex,CFStringEncoding,Boolean);
extern CFStringRef fixture_input_create(CFAllocatorRef,const UInt8*,CFIndex,CFStringEncoding,Boolean);
extern CFStringRef fixture_reverse_char_create(CFAllocatorRef,const UInt8*,CFIndex,CFStringEncoding,Boolean);
extern CFMutableStringRef fixture_input_copy(CFAllocatorRef,CFIndex,CFStringRef);
extern Boolean fixture_reverse_find_call(CFStringRef,CFStringRef,CFRange,CFStringCompareFlags,CFRange*);
static CFStringRef make(creator c,const UniChar *s,CFIndex n){
 errno=E2BIG;CFStringRef actual=c(NULL,(const UInt8*)s,n*2,kCFStringEncodingUnicode,false);int saved=errno;
 errno=E2BIG;CFStringRef expected=CFStringCreateWithBytes(NULL,(const UInt8*)s,n*2,kCFStringEncodingUnicode,false);
 assert(actual&&expected&&CFEqual(actual,expected)&&saved==errno);CFRelease(expected);return actual;
}
static void run(unsigned workers){
 const UniChar path[]={'A','/','b','.','c','/','D'};
 const UniChar plain[]={'a','b','c'};
 const UniChar unicode[]={0x00e9,'/','D'};
 const UniChar delim[]={'/'},letter[]={'B'};
 for(unsigned i=0;i<workers;i++){
  // Blocks of 128 ensure sampled distribution in all contexts.
  unsigned kind=(i/128)%4;
  const UniChar *s=kind==1?plain:kind==2?unicode:path;
  CFIndex n=kind==1||kind==2?3:7;
  CFStringRef a=make(fixture_input_create,s,n),b=make(fixture_reverse_char_create,kind==3?letter:delim,1);
  CFStringRef c=make(fixture_create,s,n);
  errno=E2BIG;CFMutableStringRef m=fixture_input_copy(NULL,0,a);int saved=errno;
  errno=E2BIG;CFMutableStringRef expected=CFStringCreateMutableCopy(NULL,0,a);
  assert(m&&expected&&CFEqual(m,expected)&&saved==errno);
  CFRange actual=CFRangeMake(-1,-1),want=actual;
  errno=E2BIG;Boolean aa=fixture_reverse_find_call(m,b,CFRangeMake(0,n),5,&actual);saved=errno;
  errno=E2BIG;Boolean bb=CFStringFindWithOptions(expected,b,CFRangeMake(0,n),5,&want);
  assert(aa==bb&&saved==errno&&(!aa||(actual.location==want.location&&actual.length==want.length)));
  CFRelease(a);CFRelease(b);CFRelease(c);CFRelease(m);CFRelease(expected);
 }
}
static void *worker(void*p){(void)p;run(512);return NULL;}
int main(void){
 run(512);pthread_t t[3];
 for(unsigned i=0;i<3;i++)assert(!pthread_create(t+i,NULL,worker,NULL));
 for(unsigned i=0;i<3;i++)assert(!pthread_join(t[i],NULL));
 puts("PASS 2048 exact target find/copy each; 6144 creates; direct CF result/errno equal");
}
