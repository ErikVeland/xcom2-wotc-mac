#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <assert.h>
int fixture_stat_target(const char *,struct stat *);
static _Atomic unsigned calls;
#include <stdatomic.h>
static void join(char out[PATH_MAX],const char *a,const char *b){int n=snprintf(out,PATH_MAX,"%s%s",a,b);assert(n>0&&n<PATH_MAX);}
static bool t(struct timespec a,struct timespec b){return a.tv_sec==b.tv_sec&&a.tv_nsec==b.tv_nsec;}
static bool eq(const struct stat *a,const struct stat *b){
 return a->st_dev==b->st_dev&&a->st_ino==b->st_ino&&a->st_gen==b->st_gen&&a->st_mode==b->st_mode&&a->st_nlink==b->st_nlink&&a->st_uid==b->st_uid&&a->st_gid==b->st_gid&&a->st_rdev==b->st_rdev&&a->st_size==b->st_size&&a->st_blocks==b->st_blocks&&a->st_blksize==b->st_blksize&&a->st_flags==b->st_flags&&t(a->st_atimespec,b->st_atimespec)&&t(a->st_mtimespec,b->st_mtimespec)&&t(a->st_ctimespec,b->st_ctimespec)&&t(a->st_birthtimespec,b->st_birthtimespec);
}
static void probe(const char *path,int expected){
 struct stat actual,witness;
 errno=E2BIG;int r=fixture_stat_target(path,&actual),saved=errno;
 atomic_fetch_add_explicit(&calls,1,memory_order_relaxed);
 errno=E2BIG;int ref=stat(path,&witness),ref_errno=errno;
 assert(r==ref&&r==(expected?-1:0)&&saved==ref_errno);
 if(expected)assert(saved==expected);else assert(eq(&actual,&witness));
}
static void append(const char *p){int f=open(p,O_WRONLY|O_APPEND);assert(f>=0);assert(write(f,"new",3)==3);assert(!close(f));}
static void create(const char *p,const char *text){int f=open(p,O_WRONLY|O_CREAT|O_EXCL,0600);assert(f>=0);assert(write(f,text,strlen(text))==(ssize_t)strlen(text));assert(!close(f));}
static void *parallel(void *p){for(unsigned i=0;i<2000;i++)probe(p,0);return NULL;}
int main(void){
 const char *g=getenv("XCOM_STAT_FIXTURE_GAME"),*w=getenv("XCOM_STAT_FIXTURE_WORKSHOP"),*p=getenv("XCOM_STAT_FIXTURE_PROFILE");
 assert(g&&w&&p);char outside[PATH_MAX],a[PATH_MAX],b[PATH_MAX],c[PATH_MAX],d[PATH_MAX],m[PATH_MAX],m2[PATH_MAX],rel[PATH_MAX],boundary[PATH_MAX],nondir[PATH_MAX],temp[PATH_MAX];
 join(a,g,"/XCOM2Data/core.upk");join(b,w,"/1/asset.UPK");join(c,p,"/XCOM2Data/core.upk");join(outside,p,"/XCOM2Data/outside.upk");
 join(d,p,"/Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/mods_lowercase/268500_lowered/1/asset.upk");
 join(m,p,"/Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/my games/XCOM2 War of the Chosen/XComGame/Config/mutable.ini");
 join(m2,p,"/Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/my games/XCOM2 War of the Chosen/XComGame/Config/missing.ini");
 join(rel,g,"/XCOM2Data/../XCOM2Data/core.upk");join(boundary,g,"/XCOM2DataSuffix/other.upk");join(nondir,a,"/other");
 join(temp,g,"/XCOM2Data/replacement.tmp");
 // Most calls are direct untracked calls; fixture target is the only one counted.
 for(unsigned i=0;i<1000;i++){struct stat s;errno=E2BIG;assert(!stat(a,&s)&&errno==E2BIG);}
 probe(a,0);probe(a,0);probe(a,0);
 append(a);probe(a,0);
 assert(!chmod(a,0644));probe(a,0);
 struct timespec ts[2]={{946684800,1234},{946684800,5678}};assert(!utimensat(AT_FDCWD,a,ts,0));probe(a,0);
 create(temp,"replace");assert(!rename(temp,a));probe(a,0);
 assert(!unlink(a));probe(a,ENOENT);probe(a,ENOENT);
 create(a,"recreated");probe(a,0);
 probe(b,0);probe(b,0);probe(c,0);probe(c,0);probe(outside,0);probe(d,0);probe(d,0);
 probe(m,0);append(m);probe(m,0);probe(m,0);
 probe(m2,ENOENT);probe(m2,ENOENT);create(m2,"exists");probe(m2,0);assert(!unlink(m2));probe(m2,ENOENT);
 probe(rel,0);probe(boundary,0);probe(nondir,ENOTDIR);
 assert(!chdir(g));probe("XCOM2Data/core.upk",0);probe("XCOM2Data/core.upk",0);assert(!chdir(w));probe("XCOM2Data/core.upk",0);
 // Kernel-rejected path and overlong path must not be dereferenced as a key or cached.
 probe((const char *)(uintptr_t)1,EFAULT);
 char huge[PATH_MAX+40];memset(huge,'a',sizeof(huge));huge[sizeof(huge)-1]=0;probe(huge,ENAMETOOLONG);
 pthread_t threads[4];for(unsigned i=0;i<4;i++)assert(!pthread_create(&threads[i],NULL,parallel,d));
 for(unsigned i=0;i<4;i++)assert(!pthread_join(threads[i],NULL));
 printf("PASS exact stat outcomes, metadata, errno, changing attributes, rename, missing transitions, alias and concurrency; target_calls=%u\n",atomic_load_explicit(&calls,memory_order_relaxed));
}
