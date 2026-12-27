#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <pthread.h>
#include <stdio.h>
extern int __tolower(int);
int fixture_add_parent(const uint16_t*,const uint16_t*);
int fixture_other_parent(const uint16_t*,const uint16_t*);
static const uint16_t a[]={'a','B',0xc4,'Q',0}, b[]={'a','b',0xc4,'R',0};
static void loop(int (*fn)(const uint16_t*,const uint16_t*),unsigned n){
 for(unsigned i=0;i<n;i++){errno=E2BIG;assert(fn(a,b)==-1&&errno==E2BIG);}
}
static void *worker(void *p){(void)p;loop(fixture_add_parent,1000);return NULL;}
int main(void){
 for(unsigned i=0;i<10000;i++){errno=E2BIG;assert(__tolower('A')=='a'&&errno==E2BIG);}
 loop(fixture_add_parent,2000);loop(fixture_other_parent,1000);
 pthread_t t[4];for(unsigned i=0;i<4;i++)assert(!pthread_create(&t[i],NULL,worker,NULL));
 for(unsigned i=0;i<4;i++)assert(!pthread_join(t[i],NULL));
 puts("PASS original fold outcomes and errno; expected exact 28000 pairs (24000 add,4000 other)");
}
