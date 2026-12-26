#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { uintptr_t data; uint32_t count, capacity; } Header;
_Static_assert(sizeof(Header)==16, "header layout");
extern void swap_header(void *, void *);
static void check_equal(Header a, Header b) {
    assert(a.data==b.data && a.count==b.count && a.capacity==b.capacity);
}
int main(void) {
    for(unsigned i=0;i<10000;i++){
        Header original={ (uintptr_t)malloc(32), i%8, 8 };
        Header expected=original, temp={0};
        assert(original.data);
        memset((void*)original.data, 0x5a, 32);
        swap_header(&temp,&original);
        check_equal(temp,expected); check_equal(original,(Header){0});
        // Simulate callback growing/reallocating the out array; preserve new pointer.
        if(i%2){temp.data=(uintptr_t)realloc((void*)temp.data,64); assert(temp.data); temp.count+=1; temp.capacity=16;}
        Header updated=temp;
        // A callback may also independently populate the original field;
        // the post-call swap preserves it for original destructor, not leakage.
        if(i%3==0){original=(Header){(uintptr_t)malloc(16),1,1}; assert(original.data);}
        Header independent=original;
        swap_header(&original,&temp);
        check_equal(original,updated); check_equal(temp,independent);
        assert(*(unsigned char*)original.data==0x5a);
        free((void*)temp.data); free((void*)original.data);
    }
    Header same={42,3,7}; swap_header(&same,&same); check_equal(same,(Header){42,3,7});
    unsigned char raw[35]={0}; Header a={100,11,12},b={200,21,22},got;
    memcpy(raw+1,&a,16); memcpy(raw+18,&b,16);
    swap_header(raw+1,raw+18); memcpy(&got,raw+1,16);check_equal(got,b);memcpy(&got,raw+18,16);check_equal(got,a);
    puts("PASS 10000 transfer/restore cycles, callback growth and independent writes, aliasing and unaligned headers");
}
