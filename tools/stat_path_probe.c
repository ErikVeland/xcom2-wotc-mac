// Opt-in private diagnostic: every actual stat still runs, with untouched results and errno.
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <mach/mach_time.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef XCOM_STAT_FIXTURE
#include <dlfcn.h>
#endif

#ifndef XCOM_STAT_SHARDS
#define XCOM_STAT_SHARDS 64u
#endif
#ifndef XCOM_STAT_SLOTS
#define XCOM_STAT_SLOTS 2048u
#endif
#ifndef XCOM_STAT_ARENA
#define XCOM_STAT_ARENA (512u*1024u)
#endif
#ifndef XCOM_STAT_SAMPLES
#define XCOM_STAT_SAMPLES 128u
#endif
_Static_assert(XCOM_STAT_SHARDS && !(XCOM_STAT_SHARDS&(XCOM_STAT_SHARDS-1)), "power-of-two shards");
_Static_assert(XCOM_STAT_SLOTS && !(XCOM_STAT_SLOTS&(XCOM_STAT_SLOTS-1)), "power-of-two slots");
enum root {DATA,WORKSHOP,DATA_ALIAS,MOD_ALIAS,LOCAL_MUTABLE,PROFILE_HOME,PROFILE_BUNDLE,INSTALL_BUNDLE,INSTALL_OTHER,PROFILE_OTHER,STEAM_OTHER,SYSTEM_ROOT,RELATIVE,AMBIGUOUS,OTHER_ABS,UNKEYED,NROOT};
static const char *root_name[NROOT]={"game_data","workshop","profile_data_alias","profile_mod_alias","local_mutable","profile_home","profile_bundle","installed_bundle","install_other","profile_other","steam_other","system","relative_spelling_only","ambiguous_spelling_only","other_absolute","unkeyed"};
enum kind {ASSET,INI,SAVE_LOG,OTHER,NKIND};
static const char *kind_name[NKIND]={"asset_extension","ini_extension","save_or_log_extension","other"};
enum obs {FIRST,SAME_OK,CHANGED_OK,SAME_ERROR,CHANGED_ERROR,TRANSITION,DROPPED,NO_KEY,NOBS};
enum failure {NO_FAILURE,MISSING,NOT_DIR,OTHER_ERROR};
struct counters {
 _Atomic uint64_t calls,ok,missing,not_dir,other_error,regular,directory,other_type;
 _Atomic uint64_t obs[NOBS],identity_change,time_change,attribute_change,size_change;
 _Atomic uint64_t stat_ticks,same_ok_ticks,diag_ticks;
};
static struct counters by_path[NROOT][NKIND], by_phase[7];
struct sample_counter {
 _Atomic uint64_t attempts,resolved[ NROOT ],equal,changed,unresolved,outside;
};
static struct sample_counter witnesses[NROOT];

struct entry { uint64_t key; uint32_t offset; uint16_t length; bool successful; int error; struct stat last; };
struct shard {
 pthread_mutex_t lock;
 uint32_t used, arena_used, failure_first, failure_key_bytes;
 struct entry entry[XCOM_STAT_SLOTS];
 char arena[XCOM_STAT_ARENA];
};
static struct shard shards[XCOM_STAT_SHARDS];
static uintptr_t stat_site;
static uint64_t start_ticks;
static mach_timebase_info_data_t timebase;
static char game[PATH_MAX],data_root[PATH_MAX],workshop[PATH_MAX],profile[PATH_MAX],data_alias[PATH_MAX],mod_alias[PATH_MAX],profile_home[PATH_MAX],profile_bundle[PATH_MAX],game_bundle[PATH_MAX],mutable_root[PATH_MAX];

static uintptr_t identify(void) {
#ifdef XCOM_STAT_FIXTURE
 return (uintptr_t)dlsym(RTLD_MAIN_ONLY,"fixture_stat_return");
#else
 const struct mach_header_64 *h=(const struct mach_header_64 *)_dyld_get_image_header(0);
 if(!h||h->magic!=MH_MAGIC_64||h->cputype!=CPU_TYPE_X86_64||h->filetype!=MH_EXECUTE||h->sizeofcmds>65536||h->ncmds>128)return 0;
 static const uint8_t uuid[16]={0xea,0xbd,0xc9,0x45,0x92,0x6f,0x3f,0xb5,0x9f,0x13,0x62,0x6d,0xb8,0xfb,0x4e,0xb1};
 static const uint8_t code[]={0x48,0x8d,0x9d,0x50,0xff,0xff,0xff,0x48,0x89,0xc7,0x48,0x89,0xde,0xe8,0xed,0x27,0x03,0x01,0x41,0x89,0xc7};
 bool uuid_ok=false,text_ok=false;
 const uint8_t *p=(const uint8_t *)(h+1),*end=p+h->sizeofcmds;
 for(uint32_t i=0;i<h->ncmds;i++){
  if((size_t)(end-p)<sizeof(struct load_command))return 0;
  const struct load_command *lc=(const struct load_command *)p;
  if(lc->cmdsize<sizeof(*lc)||lc->cmdsize>(size_t)(end-p))return 0;
  if(lc->cmd==LC_UUID&&lc->cmdsize>=sizeof(struct uuid_command))uuid_ok=!memcmp(((const struct uuid_command*)lc)->uuid,uuid,16);
  if(lc->cmd==LC_SEGMENT_64&&lc->cmdsize>=sizeof(struct segment_command_64)){
   const struct segment_command_64 *s=(const struct segment_command_64*)lc;
   if(!strncmp(s->segname,"__TEXT",16)&&s->fileoff==0&&s->vmaddr==UINT64_C(0x100000000)&&s->filesize>=UINT64_C(0x140c5db)+sizeof(code))text_ok=true;
  }
  p+=lc->cmdsize;
 }
 if(!uuid_ok||!text_ok||p!=end)return 0;
 const uint8_t *base=(const uint8_t *)h;
 if(memcmp(base+0x140c5db,code,sizeof(code)))return 0;
 return (uintptr_t)base+0x140c5ed;
#endif
}

static bool prefix(const char *p,const char *r) { size_t a=strlen(r); return a && !strncmp(p,r,a) && (!p[a]||p[a]=='/'); }
// Reject dot segments, duplicate separators; never infer canonical paths from lexical spelling alone.
static bool normal(const char *p) {
 if(*p=='/')p++;
 while(*p){
  const char *end=strchr(p,'/');
  size_t n=end?(size_t)(end-p):strlen(p);
  if(!n||(n==1&&p[0]=='.')||(n==2&&p[0]=='.'&&p[1]=='.'))return false;
  if(!end)return true;
  p=end+1;if(!*p)return false;
 }
 return true;
}
static bool format_path(char dst[PATH_MAX],const char *a,const char *b){
 if(!a||*a!='/'||!normal(a))return false;
 int n=snprintf(dst,PATH_MAX,"%s%s",a,b);
 return n>0&&n<PATH_MAX;
}
static bool init_roots(void){
#ifdef XCOM_STAT_FIXTURE
 const char *g=getenv("XCOM_STAT_FIXTURE_GAME"),*w=getenv("XCOM_STAT_FIXTURE_WORKSHOP"),*p=getenv("XCOM_STAT_FIXTURE_PROFILE");
#else
 const char *g="/Volumes/Games/SteamLibrary/steamapps/common/XCOM 2",*w="/Volumes/Games/SteamLibrary/steamapps/workshop/content/268500",*p="/Volumes/Games/BuildScratch/XCOM2/PerformancePatch-20261227/StatPathProbe";
#endif
 if(!format_path(game,g,"")||!format_path(workshop,w,"")||!format_path(profile,p,"")||
    !format_path(data_root,g,"/XCOM2Data")||!format_path(game_bundle,g,"/XCOM 2 WotC.app")||
    !format_path(data_alias,p,"/XCOM2Data")||!format_path(profile_home,p,"/Home")||
    !format_path(profile_bundle,p,"/XCOM 2 WotC.app")||
    !format_path(mod_alias,p,"/Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/mods_lowercase/268500_lowered")||
    !format_path(mutable_root,p,"/Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/my games/XCOM2 War of the Chosen/XComGame"))return false;
#ifndef XCOM_STAT_FIXTURE
 const char *home=getenv("HOME");if(!home||strcmp(home,profile_home))return false;
#endif
 return true;
}
static enum root classify(const char *p) {
 if(!normal(p))return AMBIGUOUS;
 if(*p!='/')return RELATIVE;
 if(prefix(p,data_root))return DATA;
 if(prefix(p,workshop))return WORKSHOP;
 if(prefix(p,data_alias))return DATA_ALIAS;
 if(prefix(p,mod_alias))return MOD_ALIAS;
 if(prefix(p,mutable_root)||prefix(p,profile_home)){
  if(prefix(p,mutable_root))return LOCAL_MUTABLE;
  return PROFILE_HOME;
 }
 if(prefix(p,profile_bundle))return PROFILE_BUNDLE;
 if(prefix(p,game_bundle))return INSTALL_BUNDLE;
 if(prefix(p,game))return INSTALL_OTHER;
 if(prefix(p,profile))return PROFILE_OTHER;
 if(prefix(p,"/Volumes/Games/SteamLibrary"))return STEAM_OTHER;
 if(prefix(p,"/System")||prefix(p,"/usr")||prefix(p,"/Library"))return SYSTEM_ROOT;
 return OTHER_ABS;
}
static enum kind extension(const char *p) {
 const char *slash=strrchr(p,'/');const char *dot=strrchr(p,'.');
 if(!dot||(slash&&dot<slash))return OTHER;
 char e[16];size_t n=strlen(dot);if(n>=sizeof(e)) return OTHER;
 for(size_t i=0;i<=n;i++){char c=dot[i];e[i]=c>='A'&&c<='Z'?c+('a'-'A'):c;}
 if(!strcmp(e,".upk")||!strcmp(e,".u")||!strcmp(e,".umap")||!strcmp(e,".tfc")||!strcmp(e,".bik"))return ASSET;
 if(!strcmp(e,".ini"))return INI;
 if(!strcmp(e,".log")||!strcmp(e,".sav")||!strcmp(e,".save"))return SAVE_LOG;
 return OTHER;
}
static uint64_t hash_path(const char *p,size_t n) {
 uint64_t h=UINT64_C(14695981039346656037);
 for(size_t i=0;i<n;i++)h=(h^(uint8_t)p[i])*UINT64_C(1099511628211);
#ifdef XCOM_STAT_FIXTURE_COLLIDE
 h=1; // Exercise identical hashes with different exact keys.
#endif
 return h?h:1;
}
enum change {IDENTITY=1,TIMES=2,ATTR=4,SIZE=8};
static bool ts_eq(struct timespec a,struct timespec b){return a.tv_sec==b.tv_sec&&a.tv_nsec==b.tv_nsec;}
static unsigned changes(const struct stat *a,const struct stat *b){
 unsigned c=0;
 if(a->st_dev!=b->st_dev||a->st_ino!=b->st_ino||a->st_gen!=b->st_gen)c|=IDENTITY;
 if(!ts_eq(a->st_atimespec,b->st_atimespec)||!ts_eq(a->st_mtimespec,b->st_mtimespec)||!ts_eq(a->st_ctimespec,b->st_ctimespec)||!ts_eq(a->st_birthtimespec,b->st_birthtimespec))c|=TIMES;
 if(a->st_mode!=b->st_mode||a->st_nlink!=b->st_nlink||a->st_uid!=b->st_uid||a->st_gid!=b->st_gid||a->st_rdev!=b->st_rdev||a->st_flags!=b->st_flags)c|=ATTR;
 if(a->st_size!=b->st_size||a->st_blocks!=b->st_blocks||a->st_blksize!=b->st_blksize)c|=SIZE;
 return c;
}

static enum obs remember(const char *p,size_t n,bool ok,int error,const struct stat *st,unsigned *changed) {
 uint64_t k=hash_path(p,n);
 struct shard *s=&shards[(k>>32)&(XCOM_STAT_SHARDS-1)];
 if(pthread_mutex_trylock(&s->lock)!=0)return DROPPED; // Diagnostic must not block a game caller.
 enum obs result=DROPPED;
 for(unsigned i=0;i<XCOM_STAT_SLOTS&&i<128;i++){
  struct entry *e=&s->entry[((unsigned)k+i)&(XCOM_STAT_SLOTS-1)];
  if(!e->key){
   if(s->used>=XCOM_STAT_SLOTS*3/4||n+1>XCOM_STAT_ARENA-s->arena_used)break;
   // Reserve most admission capacity for successful observations. A flood of
   // never-seen misses must not crowd out all subsequent positive keys.
   if(!ok&&(s->failure_first>=XCOM_STAT_SLOTS/4||n+1>XCOM_STAT_ARENA/4-s->failure_key_bytes))break;
   if(!ok){s->failure_first++;s->failure_key_bytes+=(uint32_t)n+1;}
   e->key=k;e->offset=s->arena_used;e->length=(uint16_t)n;
   memcpy(s->arena+e->offset,p,n+1);s->arena_used+=(uint32_t)n+1;s->used++;
   result=FIRST;
  }else if(e->key==k&&e->length==n&&!memcmp(s->arena+e->offset,p,n)){
   if(e->successful!=ok)result=TRANSITION;
   else if(ok){*changed=changes(&e->last,st);result=*changed?CHANGED_OK:SAME_OK;}
   else result=e->error==error?SAME_ERROR:CHANGED_ERROR;
  }else continue;
  e->successful=ok;e->error=ok?0:error;
  if(ok)e->last=*st;
  break;
 }
 pthread_mutex_unlock(&s->lock);
 return result;
}
static void incr(_Atomic uint64_t *n,uint64_t delta){atomic_fetch_add_explicit(n,delta,memory_order_relaxed);}
static bool take_sample(struct sample_counter *s){
 uint64_t n=atomic_load_explicit(&s->attempts,memory_order_relaxed);
 while(n<XCOM_STAT_SAMPLES)if(atomic_compare_exchange_weak_explicit(&s->attempts,&n,n+1,memory_order_relaxed,memory_order_relaxed))return true;
 return false;
}
static void witness(const char *p,enum root r,const struct stat *original) {
 // Only sample successful calls inside explicit trusted lexical roots. The protected
 // game sandbox still denies Media/Library reads. Do not inspect unrelated paths.
 if(r!=DATA&&r!=WORKSHOP&&r!=DATA_ALIAS&&r!=MOD_ALIAS)return;
 struct sample_counter *s=&witnesses[r];if(!take_sample(s))return;
 char resolved[PATH_MAX];
 if(!realpath(p,resolved)){incr(&s->unresolved,1);return;}
 enum root canonical=classify(resolved);
 incr(&s->resolved[canonical],1);
 if(canonical!=DATA&&canonical!=WORKSHOP){incr(&s->outside,1);return;}
 struct stat st;
 if(stat(resolved,&st)!=0){incr(&s->unresolved,1);return;}
 if(changes(original,&st))incr(&s->changed,1);
 else incr(&s->equal,1);
 // This is a sampled contemporaneous witness, NOT a generation promise.
}
static void record(struct counters *c,bool ok,enum failure failure,const struct stat *s,enum obs o,unsigned changed,uint64_t dt,uint64_t diagnostic) {
 incr(&c->calls,1);incr(&c->obs[o],1);incr(&c->stat_ticks,dt);incr(&c->diag_ticks,diagnostic);
 if(ok){
  incr(&c->ok,1);
  if(S_ISREG(s->st_mode))incr(&c->regular,1);else if(S_ISDIR(s->st_mode))incr(&c->directory,1);else incr(&c->other_type,1);
 }else if(failure==MISSING)incr(&c->missing,1);else if(failure==NOT_DIR)incr(&c->not_dir,1);else incr(&c->other_error,1);
 if(o==SAME_OK)incr(&c->same_ok_ticks,dt);
 if(changed&IDENTITY)incr(&c->identity_change,1);
 if(changed&TIMES)incr(&c->time_change,1);
 if(changed&ATTR)incr(&c->attribute_change,1);
 if(changed&SIZE)incr(&c->size_change,1);
}
static unsigned phase(uint64_t now) {
 double sec=(double)(now-start_ticks)*timebase.numer/timebase.denom/1e9;
 if(sec<30)return 0;if(sec<60)return 1;if(sec<90)return 2;if(sec<120)return 3;if(sec<150)return 4;if(sec<180)return 5;return 6;
}
__attribute__((noinline))
static int measured_stat(const char *p,struct stat *st) {
 if(!stat_site||(uintptr_t)__builtin_return_address(0)!=stat_site)return stat(p,st);
 int before=errno;uint64_t t=mach_absolute_time();errno=before;
 int r=stat(p,st),saved=errno;
 uint64_t done=mach_absolute_time();
 bool ok=r==0;
 enum failure f=ok?NO_FAILURE:(saved==ENOENT?MISSING:(saved==ENOTDIR?NOT_DIR:OTHER_ERROR));
 enum obs o=NO_KEY;enum root root=UNKEYED;enum kind kind=OTHER;unsigned changed=0;
 // Avoid dereferencing a rejected pointer or a pathname of unknown validity.
 // Only inspect known synchronous path-lookup outcomes with a bounded NUL-terminated path.
 if(p&&(ok||saved==ENOENT||saved==ENOTDIR||saved==EACCES||saved==EPERM||saved==ELOOP)){
  size_t n=strnlen(p,PATH_MAX);
  if(n&&n<PATH_MAX){
   char local[PATH_MAX];memcpy(local,p,n+1);
   root=classify(local);kind=extension(local);
   o=remember(local,n,ok,saved,st,&changed);
   if(ok&&(o==FIRST||o==TRANSITION))witness(local,root,st);
  }
 }
 const uint64_t diagnostic=mach_absolute_time()-done;
 record(&by_path[root][kind],ok,f,st,o,changed,done-t,diagnostic);
 record(&by_phase[phase(t)],ok,f,st,o,changed,done-t,diagnostic);
 errno=saved;return r;
}
#define INTERPOSE(repl,orig) \
 __attribute__((used,section("__DATA,__interpose"))) static const struct {const void *replacement;const void *replacee;} interpose_##orig={(const void*)&repl,(const void*)&orig}
INTERPOSE(measured_stat,stat);
__attribute__((constructor)) static void loaded(void){
 int saved=errno;
 if(mach_timebase_info(&timebase)==KERN_SUCCESS&&timebase.numer&&timebase.denom&&init_roots()){
  uintptr_t site=identify();bool good=site!=0;
  if(good)for(unsigned i=0;i<XCOM_STAT_SHARDS;i++)if(pthread_mutex_init(&shards[i].lock,NULL)!=0){good=false;break;}
  if(good){start_ticks=mach_absolute_time();stat_site=site;}
 }
 fprintf(stderr,"XCOM_STAT_PATH %s table_slots=%u maximum_key_bytes=%u canonical_sample_per_root=%u new_failure_admission_cap=25pct cache=disabled\n",stat_site?"active":"inactive",XCOM_STAT_SLOTS*XCOM_STAT_SHARDS,XCOM_STAT_ARENA*XCOM_STAT_SHARDS,XCOM_STAT_SAMPLES);
 errno=saved;
}
#define L(x) atomic_load_explicit(&(x),memory_order_relaxed)
static double ms(uint64_t t){return timebase.denom?(double)t*timebase.numer/timebase.denom/1.e6:0;}
static void report_row(const char *type,const char *a,const char *b,struct counters *c){
 if(!L(c->calls))return;
 fprintf(stderr,"XCOM_STAT_PATH %s=%s kind=%s calls=%"PRIu64" ok=%"PRIu64" enoent=%"PRIu64" enotdir=%"PRIu64" other_error=%"PRIu64" regular=%"PRIu64" directory=%"PRIu64" other_type=%"PRIu64" first=%"PRIu64" same_ok=%"PRIu64" changed_ok=%"PRIu64" same_error=%"PRIu64" changed_error=%"PRIu64" transition=%"PRIu64" dropped=%"PRIu64" unkeyed=%"PRIu64" changed_identity=%"PRIu64" changed_time=%"PRIu64" changed_attr=%"PRIu64" changed_size=%"PRIu64" stat_ms=%.3f same_ok_stat_ms=%.3f diag_ms=%.3f\n",
 type,a,b,L(c->calls),L(c->ok),L(c->missing),L(c->not_dir),L(c->other_error),L(c->regular),L(c->directory),L(c->other_type),
 L(c->obs[FIRST]),L(c->obs[SAME_OK]),L(c->obs[CHANGED_OK]),L(c->obs[SAME_ERROR]),L(c->obs[CHANGED_ERROR]),L(c->obs[TRANSITION]),L(c->obs[DROPPED]),L(c->obs[NO_KEY]),
 L(c->identity_change),L(c->time_change),L(c->attribute_change),L(c->size_change),ms(L(c->stat_ticks)),ms(L(c->same_ok_ticks)),ms(L(c->diag_ticks)));
}
__attribute__((destructor)) static void report(void){
 int saved=errno;uint64_t totals=0;
 for(unsigned i=0;i<NROOT;i++)for(unsigned j=0;j<NKIND;j++){
  totals+=L(by_path[i][j].calls);report_row("root",root_name[i],kind_name[j],&by_path[i][j]);
 }
 static const char *phases[7]={"0-30s","30-60s","60-90s","90-120s","120-150s","150-180s","180s+"};
 for(unsigned i=0;i<7;i++)report_row("phase",phases[i],"all",&by_phase[i]);
 for(unsigned i=0;i<NROOT;i++){
  struct sample_counter *s=&witnesses[i];if(!L(s->attempts))continue;
  fprintf(stderr,"XCOM_STAT_PATH witness=%s attempts=%"PRIu64" equal=%"PRIu64" changed=%"PRIu64" unresolved=%"PRIu64" outside=%"PRIu64,root_name[i],L(s->attempts),L(s->equal),L(s->changed),L(s->unresolved),L(s->outside));
  for(unsigned j=0;j<NROOT;j++)if(L(s->resolved[j]))fprintf(stderr," canonical_%s=%"PRIu64,root_name[j],L(s->resolved[j]));
  fputc('\n',stderr);
 }
 fprintf(stderr,"XCOM_STAT_PATH complete calls=%" PRIu64 " cache=disabled\n",totals);
 errno=saved;
}
