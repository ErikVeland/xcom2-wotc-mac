// Read-only, opt-in diagnostic for three exact CoreFoundation call edges.
#include <CoreFoundation/CoreFoundation.h>
#include <errno.h>
#include <inttypes.h>
#include <mach/mach_time.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef XCOM_CF_FIXTURE
#include <dlfcn.h>
#endif
enum op{CREATE,COPY,FIND,NOP};
enum ctx{REVERSE_INPUT,REVERSE_CHAR,OTHER,UNKNOWN,NCTX};
static const char *opname[NOP]={"create","copy","find"};
static const char *ctxname[NCTX]={"reverse_input","reverse_character","other","unknown"};
static uintptr_t edges[NOP],rev_copy,rev_input,rev_char,rev_char_parent,rev_find;
static mach_timebase_info_data_t tb;
static struct {
 _Atomic uint64_t calls,samples,ticks,ascii_delimiter,other_ascii,nonascii,unqualified,hits,mismatches;
} stats[NOP][NCTX];
static _Thread_local uint64_t seq[NOP][NCTX];
static inline void add(_Atomic uint64_t *p,uint64_t value){atomic_fetch_add_explicit(p,value,memory_order_relaxed);}
static bool identify(void){
#ifdef XCOM_CF_FIXTURE
 edges[CREATE]=(uintptr_t)dlsym(RTLD_MAIN_ONLY,"fixture_create_edge");
 edges[COPY]=(uintptr_t)dlsym(RTLD_MAIN_ONLY,"fixture_copy_edge");
 edges[FIND]=(uintptr_t)dlsym(RTLD_MAIN_ONLY,"fixture_find_edge");
 rev_copy=(uintptr_t)dlsym(RTLD_MAIN_ONLY,"fixture_input_copy_return");
 rev_input=(uintptr_t)dlsym(RTLD_MAIN_ONLY,"fixture_reverse_input");
 rev_char=(uintptr_t)dlsym(RTLD_MAIN_ONLY,"fixture_char_edge");
 rev_char_parent=(uintptr_t)dlsym(RTLD_MAIN_ONLY,"fixture_reverse_char");
 rev_find=(uintptr_t)dlsym(RTLD_MAIN_ONLY,"fixture_reverse_find");
 return edges[CREATE]&&edges[COPY]&&edges[FIND]&&rev_copy&&rev_input&&rev_char&&rev_char_parent&&rev_find;
#else
 const char *home=getenv("HOME");
 if(!home||strcmp(home,"/Volumes/Games/BuildScratch/XCOM2/PerformancePatch-20261227/CFStringProbe/Home"))return false;
 const struct mach_header_64 *h=(const struct mach_header_64*)_dyld_get_image_header(0);
 if(!h||h->magic!=MH_MAGIC_64||h->cputype!=CPU_TYPE_X86_64||h->filetype!=MH_EXECUTE||h->sizeofcmds>65536||h->ncmds>128)return false;
 static const uint8_t uuid[]={0xea,0xbd,0xc9,0x45,0x92,0x6f,0x3f,0xb5,0x9f,0x13,0x62,0x6d,0xb8,0xfb,0x4e,0xb1};
 static const uint8_t constructor[]={0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x53,0x50,0x49,0x89,0xfe,0x48,0x8d,0x05};
 static const uint8_t create[]={0x48,0x89,0xc7,0x4c,0x89,0xfe,0x48,0x89,0xda,0xe8,0xf1,0xe8,0xde,0x00,0x48,0x89,0xc3,0x4d,0x8b,0x7e,0x08};
 static const uint8_t copy[]={0xe8,0xe5,0x85,0x01,0x00,0x31,0xf6,0x48,0x89,0xc7,0x48,0x89,0xda,0xe8,0xba,0xe8,0xde,0x00};
 static const uint8_t find_prologue[]={0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x53,0x48,0x83,0xec,0x18};
 static const uint8_t find[]={0x4c,0x8d,0x4d,0xd8,0x31,0xd2,0x41,0xb8,0x05,0,0,0,0xe8,0xeb,0xe4,0xde,0x00,0x3c,0x01,0x48,0x19,0xc0,0x48,0x0b};
 static const uint8_t rev_prologue[]={0x55,0x48,0x89,0xe5,0x41,0x56,0x53,0x48,0x83,0xec,0x50,0x89,0xf3,0x49};
 static const uint8_t rev_create[]={0xe8,0xbd,0xc5,0x04,0x00,0x48};
 static const uint8_t rev_search[]={0xe8,0x0e,0xc9,0x04,0x00};
 static const uint8_t char_create[]={0x55,0x48,0x89,0xe5,0x48,0x83,0xec,0x10,0x66,0x89,0x75,0xfe,0x48,0x8d,0x75,0xfe,0xba,1,0,0,0,0xe8,0xf6,0x4e,0x09,0x00};
 static const uint8_t rev_char_call[]={0xe8,0xa2,0x76,0xfb,0xff};
 bool uuid_ok=false,text_ok=false;
 const uint8_t *p=(const uint8_t*)(h+1),*end=p+h->sizeofcmds;
 for(uint32_t i=0;i<h->ncmds;i++){
  if((size_t)(end-p)<sizeof(struct load_command))return false;
  const struct load_command *l=(const struct load_command*)p;
  if(l->cmdsize<sizeof(*l)||l->cmdsize>(size_t)(end-p))return false;
  if(l->cmd==LC_UUID&&l->cmdsize>=sizeof(struct uuid_command))uuid_ok=!memcmp(((const struct uuid_command*)l)->uuid,uuid,sizeof(uuid));
  if(l->cmd==LC_SEGMENT_64&&l->cmdsize>=sizeof(struct segment_command_64)){
   const struct segment_command_64 *s=(const struct segment_command_64*)l;
   if(!strncmp(s->segname,"__TEXT",16)&&s->fileoff==0&&s->vmaddr==UINT64_C(0x100000000)&&s->filesize>=0x164e97c+sizeof(find))text_ok=true;
  }p+=l->cmdsize;
 }
 const uint8_t *b=(const uint8_t*)h;
 if(!uuid_ok||!text_ok||p!=end)return false;
#define CHECK(addr,bytes) if(memcmp(b+addr,bytes,sizeof(bytes)))return false
 CHECK(0x164e4d0,constructor);CHECK(0x164e549,create);CHECK(0x164e576,copy);
 CHECK(0x164e930,find_prologue);CHECK(0x164e97c,find);
 CHECK(0x1601fe0,rev_prologue);CHECK(0x1601ffe,rev_create);CHECK(0x160201d,rev_search);
 CHECK(0x15b96b0,char_create);CHECK(0x1602009,rev_char_call);
#undef CHECK
 edges[CREATE]=(uintptr_t)b+0x164e557;edges[COPY]=(uintptr_t)b+0x164e588;edges[FIND]=(uintptr_t)b+0x164e98d;
 rev_input=(uintptr_t)b+0x1602003;rev_copy=rev_input;rev_char=(uintptr_t)b+0x15b96ca;rev_char_parent=(uintptr_t)b+0x160200e;rev_find=(uintptr_t)b+0x1602022;
 return true;
#endif
}
static inline uintptr_t older(uintptr_t p,uintptr_t n){
 return n>p && n-p<=512 && !(n&(sizeof(uintptr_t)-1)) ? n:0;
}
static enum ctx classify(enum op op,uintptr_t *frame){
 // Only reached at a verified frame-pointer-bearing engine call edge.
 uintptr_t f=older((uintptr_t)frame,frame[0]);
 if(!f)return UNKNOWN;
 uintptr_t parent=((uintptr_t*)f)[1];
 if(op==FIND)return parent==rev_find?REVERSE_INPUT:OTHER;
 if(parent==(op==COPY?rev_copy:rev_input))return REVERSE_INPUT;
 if(parent==rev_char){
  uintptr_t g=older(f,((uintptr_t*)f)[0]);
  if(!g)return UNKNOWN;
  if(((uintptr_t*)g)[1]==rev_char_parent)return REVERSE_CHAR;
 }
 return OTHER;
}
static inline bool choose(enum op op,enum ctx ctx){
 add(&stats[op][ctx].calls,1);
 return (++seq[op][ctx]&127)==1;
}
static inline void elapsed(enum op op,enum ctx ctx,uint64_t start){
 uint64_t dt=mach_absolute_time()-start;add(&stats[op][ctx].ticks,dt);add(&stats[op][ctx].samples,1);
}
__attribute__((noinline)) static CFStringRef measure_create(CFAllocatorRef al,const UInt8 *bytes,CFIndex n,CFStringEncoding enc,Boolean external){
 if(!edges[CREATE]||(uintptr_t)__builtin_return_address(0)!=edges[CREATE])return CFStringCreateWithBytes(al,bytes,n,enc,external);
 int incoming=errno;enum ctx c=classify(CREATE,__builtin_frame_address(0));bool sample=choose(CREATE,c);
 uint64_t start=sample?mach_absolute_time():0;errno=incoming;
 CFStringRef out=CFStringCreateWithBytes(al,bytes,n,enc,external);int saved=errno;
 if(sample)elapsed(CREATE,c,start);
 errno=saved;return out;
}
__attribute__((noinline)) static CFMutableStringRef measure_copy(CFAllocatorRef al,CFIndex max,CFStringRef str){
 if(!edges[COPY]||(uintptr_t)__builtin_return_address(0)!=edges[COPY])return CFStringCreateMutableCopy(al,max,str);
 int incoming=errno;enum ctx c=classify(COPY,__builtin_frame_address(0));bool sample=choose(COPY,c);
 uint64_t start=sample?mach_absolute_time():0;errno=incoming;
 CFMutableStringRef out=CFStringCreateMutableCopy(al,max,str);int saved=errno;
 if(sample)elapsed(COPY,c,start);
 errno=saved;return out;
}
__attribute__((noinline)) static Boolean measure_find(CFStringRef str,CFStringRef needle,CFRange range,CFStringCompareFlags flags,CFRange *result){
 if(!edges[FIND]||(uintptr_t)__builtin_return_address(0)!=edges[FIND])return CFStringFindWithOptions(str,needle,range,flags,result);
 int incoming=errno;enum ctx c=classify(FIND,__builtin_frame_address(0));bool sample=choose(FIND,c);
 uint64_t start=sample?mach_absolute_time():0;errno=incoming;
 Boolean out=CFStringFindWithOptions(str,needle,range,flags,result);int saved=errno;
 if(sample){
  elapsed(FIND,c,start);
  // Sample only proven reverse-character wrapper. Extra diagnostic reads use CF's
  // own public API; bounded to 4096 UTF-16 code units, no raw data emitted.
  if(c==REVERSE_INPUT){
   CFIndex n=CFStringGetLength(str);
   if(flags==5&&CFStringGetLength(needle)==1&&range.location==0&&range.length==n&&n>=0&&n<=4096){
    UniChar ch=CFStringGetCharacterAtIndex(needle,0);
    UniChar buf[4096];if(n)CFStringGetCharacters(str,range,buf);
    bool ascii=ch>0&&ch<=127;CFIndex last=-1;
    for(CFIndex i=0;i<n;i++){if(!buf[i]||buf[i]>127)ascii=false;if(buf[i]==ch)last=i;}
    if(ascii&&(ch=='.'||ch=='/'||ch=='\\')){
     add(&stats[FIND][c].ascii_delimiter,1);
     if(out)add(&stats[FIND][c].hits,1);
     if((last>=0)!=!!out ||(out&&(!result||result->location!=last||result->length!=1)))add(&stats[FIND][c].mismatches,1);
    }else if(ascii)add(&stats[FIND][c].other_ascii,1);
    else add(&stats[FIND][c].nonascii,1);
   }else add(&stats[FIND][c].unqualified,1);
  }
 }
 errno=saved;return out;
}
#define INTERPOSE(r,o) __attribute__((used,section("__DATA,__interpose"))) static const struct{const void *replacement,*replacee;} interpose_##o={(const void*)&r,(const void*)&o}
INTERPOSE(measure_create,CFStringCreateWithBytes);
INTERPOSE(measure_copy,CFStringCreateMutableCopy);
INTERPOSE(measure_find,CFStringFindWithOptions);
__attribute__((constructor)) static void loaded(void){
 int saved=errno;if(mach_timebase_info(&tb)!=KERN_SUCCESS||!tb.numer||!tb.denom||!identify())memset(edges,0,sizeof(edges));
 fprintf(stderr,"XCOM_CF_STRING %s sample_every=128 raw_data=none\n",edges[CREATE]?"active":"inactive");errno=saved;
}
#define L(x) atomic_load_explicit(&(x),memory_order_relaxed)
__attribute__((destructor)) static void report(void){
 int saved=errno;
 for(unsigned o=0;o<NOP;o++)for(unsigned c=0;c<NCTX;c++)if(L(stats[o][c].calls))
  fprintf(stderr,"XCOM_CF_STRING op=%s context=%s calls=%"PRIu64" samples=%"PRIu64" sampled_ms=%.6f ascii_delimiter=%"PRIu64" other_ascii=%"PRIu64" nonascii=%"PRIu64" unqualified=%"PRIu64" hits=%"PRIu64" mismatches=%"PRIu64"\n",opname[o],ctxname[c],L(stats[o][c].calls),L(stats[o][c].samples),tb.denom?(double)L(stats[o][c].ticks)*tb.numer/tb.denom/1e6:0,L(stats[o][c].ascii_delimiter),L(stats[o][c].other_ascii),L(stats[o][c].nonascii),L(stats[o][c].unqualified),L(stats[o][c].hits),L(stats[o][c].mismatches));
 fprintf(stderr,"XCOM_CF_STRING complete\n");errno=saved;
}
