#include <assert.h>
#include <sys/stat.h>
#include <sched.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
static void *run(void *unused) {
 (void)unused;
 struct stat s;
 for(int i=0;i<5000;i++) {
  errno=E2BIG; assert(stat("/dev/null",&s)==0); assert(S_ISCHR(s.st_mode)); assert(errno==E2BIG);
  errno=0; assert(stat("/xcomfixture-this-path-does-not-exist-7a8bc", &s)==-1);assert(errno==ENOENT);
  assert(sched_yield()==0);
 }
 return NULL;
}
int main(void) {
 pthread_t t[4];for(int i=0;i<4;i++)assert(pthread_create(&t[i],NULL,run,NULL)==0);
 for(int i=0;i<4;i++) assert(pthread_join(t[i],NULL)==0);
 puts("PASS: 40000 stat calls, 20000 yields, unchanged results and errno");
}

