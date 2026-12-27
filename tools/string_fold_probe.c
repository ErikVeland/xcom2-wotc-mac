// Private diagnostic of exact original UTF-16 fold pair calls; no result changes or raw strings.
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
#ifdef XCOM_FOLD_FIXTURE
#include <dlfcn.h>
#endif
extern int __tolower(int);
static uintptr_t first_pc,second_pc,add_parent;
static mach_timebase_info_data_t tb;
enum context{ADD_UNIQUE,OTHER,UNKNOWN,NCTX};
static const char *context_name[NCTX]={"add_unique","other_comparator_parent","unknown_frame"};
static struct {
 _Atomic uint64_t pairs,equal_ascii,unequal_ascii,nonascii,fold_equal,fold_mismatch;
 _Atomic uint64_t sampled_calls,sampled_ticks;
} stats[NCTX];
static _Atomic uint64_t first_calls,second_calls,orphan_first,orphan_second;
static _Thread_local struct{bool pending,sample;unsigned x,fold;uintptr_t frame,parent;uint64_t seq,first_dt;} state;
static void add(_Atomic uint64_t *x,uint64_t v){atomic_fetch_add_explicit(x,v,memory_order_relaxed);}
static bool identify(void){
#ifdef XCOM_FOLD_FIXTURE
 first_pc=(uintptr_t)dlsym(RTLD_MAIN_ONLY,"fixture_fold_first_return");
 second_pc=(uintptr_t)dlsym(RTLD_MAIN_ONLY,"fixture_fold_second_return");
 add_parent=(uintptr_t)dlsym(RTLD_MAIN_ONLY,"fixture_add_parent_return");
 return first_pc&&second_pc&&add_parent;
#else
 const char *home=getenv("HOME");
 if(!home||strcmp(home,"/Volumes/Games/BuildScratch/XCOM2/PerformancePatch-20261227/StringFoldProbe/Home"))return false;
 const struct mach_header_64 *h=(const struct mach_header_64*)_dyld_get_image_header(0);
 if(!h||h->magic!=MH_MAGIC_64||h->cputype!=CPU_TYPE_X86_64||h->filetype!=MH_EXECUTE||h->sizeofcmds>65536||h->ncmds>128)return false;
 static const uint8_t uuid[]={0xea,0xbd,0xc9,0x45,0x92,0x6f,0x3f,0xb5,0x9f,0x13,0x62,0x6d,0xb8,0xfb,0x4e,0xb1};
 static const uint8_t cmp_prologue[]={0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x53,0x50,0x49,0x89,0xf6,0x48,0x89,0xfb};
 static const uint8_t calls[]={0x0f,0xb7,0xf8,0xe8,0x7d,0xb4,0xe3,0x00,0x41,0x89,0xc7,0x41,0x0f,0xb7,0x3e,0xe8,0x71,0xb4,0xe3,0x00,0x66,0x41,0x39,0xc7};
 static const uint8_t caller[]={0x4c,0x89,0xef,0xe8,0x24,0xb9,0xfb,0x00,0x85,0xc0,0x74,0x34};
 bool good_uuid=false,good_text=false;
 const uint8_t *p=(const uint8_t *)(h+1),*end=p+h->sizeofcmds;
 for(uint32_t i=0;i<h->ncmds;i++){
  if((size_t)(end-p)<sizeof(struct load_command))return false;
  const struct load_command *l=(const struct load_command*)p;
  if(l->cmdsize<sizeof(*l)||l->cmdsize>(size_t)(end-p))return false;
  if(l->cmd==LC_UUID&&l->cmdsize>=sizeof(struct uuid_command))good_uuid=!memcmp(((const struct uuid_command*)l)->uuid,uuid,sizeof(uuid));
  if(l->cmd==LC_SEGMENT_64&&l->cmdsize>=sizeof(struct segment_command_64)){
   const struct segment_command_64 *s=(const struct segment_command_64*)l;
   if(!strncmp(s->segname,"__TEXT",16)&&s->fileoff==0&&s->vmaddr==UINT64_C(0x100000000)&&s->filesize>=UINT64_C(0x16028e7)+sizeof(calls)&&s->filesize>=UINT64_C(0x646f94)+sizeof(caller))good_text=true;
  }p+=l->cmdsize;
 }
 if(!good_uuid||!good_text||p!=end)return false;
 const uint8_t *b=(const uint8_t*)h;
 if(memcmp(b+0x16028c0,cmp_prologue,sizeof(cmp_prologue))||memcmp(b+0x16028e7,calls,sizeof(calls))||memcmp(b+0x646f94,caller,sizeof(caller)))return false;
 first_pc=(uintptr_t)b+0x16028ef;second_pc=(uintptr_t)b+0x16028fb;add_parent=(uintptr_t)b+0x646f9c;return true;
#endif
}
__attribute__((noinline))
static int measured_fold(int c){
 uintptr_t pc=(uintptr_t)__builtin_return_address(0);
 if(!first_pc||(pc!=first_pc&&pc!=second_pc))return __tolower(c);
 // Exact pinned comparator saves frame pointer and its own return address.
 // Bound older-frame distance/alignment before reading only that frame's return address.
 uintptr_t *frame=(uintptr_t*)__builtin_frame_address(0);
 uintptr_t prev=frame[0],here=(uintptr_t)frame,parent=0;
 if(prev>here&&prev-here<=512&&!(prev&(sizeof(uintptr_t)-1)))parent=((uintptr_t*)prev)[1];
 bool first=pc==first_pc;
 bool matched=!first&&state.pending&&state.frame==prev&&state.parent==parent;
 if(first){if(state.pending)add(&orphan_first,1);state.seq++;state.sample=(state.seq&1023)==0;}
 bool sample=(first||matched)&&state.sample;
 int before=errno;uint64_t tick=sample?mach_absolute_time():0;errno=before;
 int folded=__tolower(c),saved=errno;
 uint64_t dt=sample?mach_absolute_time()-tick:0;
 if(first){
  add(&first_calls,1);state.pending=true;state.x=(unsigned)c;state.fold=(uint16_t)folded;state.frame=prev;state.parent=parent;state.first_dt=dt;
 }else{
  add(&second_calls,1);
  if(!matched||c<0||c>65535||state.x>65535){add(&orphan_second,1);}
  else{
   enum context ctx=!parent?UNKNOWN:(parent==add_parent?ADD_UNIQUE:OTHER);
   add(&stats[ctx].pairs,1);
   if(state.x<=127&&(unsigned)c<=127){
    if(state.x==(unsigned)c)add(&stats[ctx].equal_ascii,1);else add(&stats[ctx].unequal_ascii,1);
   }else add(&stats[ctx].nonascii,1);
   if(state.fold==(uint16_t)folded)add(&stats[ctx].fold_equal,1);else add(&stats[ctx].fold_mismatch,1);
   if(sample){add(&stats[ctx].sampled_calls,2);add(&stats[ctx].sampled_ticks,state.first_dt+dt);}
  }state.pending=false;
 }
 errno=saved;return folded;
}
#define INTERPOSE(repl,orig) \
 __attribute__((used,section("__DATA,__interpose"))) static const struct {const void*replacement;const void*replacee;} interpose_##orig={(const void*)&repl,(const void*)&orig}
INTERPOSE(measured_fold,__tolower);
__attribute__((constructor)) static void loaded(void){
 int saved=errno;if(mach_timebase_info(&tb)!=KERN_SUCCESS||!tb.numer||!tb.denom||!identify())first_pc=second_pc=add_parent=0;
 fprintf(stderr,"XCOM_STRING_FOLD %s sample_every_pairs=1024 raw_data=none\n",first_pc?"active":"inactive");errno=saved;
}
#define L(x) atomic_load_explicit(&(x),memory_order_relaxed)
__attribute__((destructor)) static void report(void){
 int saved=errno;
 for(unsigned i=0;i<NCTX;i++)if(L(stats[i].pairs))
  fprintf(stderr,"XCOM_STRING_FOLD context=%s pairs=%"PRIu64" equal_ascii=%"PRIu64" unequal_ascii=%"PRIu64" nonascii=%"PRIu64" fold_equal=%"PRIu64" fold_mismatch=%"PRIu64" sampled_calls=%"PRIu64" sampled_fold_ms=%.6f\n",
   context_name[i],L(stats[i].pairs),L(stats[i].equal_ascii),L(stats[i].unequal_ascii),L(stats[i].nonascii),L(stats[i].fold_equal),L(stats[i].fold_mismatch),L(stats[i].sampled_calls),tb.denom?(double)L(stats[i].sampled_ticks)*tb.numer/tb.denom/1e6:0);
 fprintf(stderr,"XCOM_STRING_FOLD complete first=%"PRIu64" second=%"PRIu64" orphan_first=%"PRIu64" orphan_second=%"PRIu64"\n",L(first_calls),L(second_calls),L(orphan_first),L(orphan_second));
 errno=saved;
}
