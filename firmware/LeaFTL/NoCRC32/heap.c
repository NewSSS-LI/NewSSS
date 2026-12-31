#include <stddef.h>
#include <stdint.h>
#include <errno.h>
/* Cached PS DDR beyond the CRZ tables, not the 8 KiB linker heap. */
void *_sbrk(ptrdiff_t increment){
    static uintptr_t cursor=0x24000000u;
    uintptr_t old=cursor;
    int64_t next=(int64_t)cursor+increment;
    if(next>0x34000000||next<0x24000000){errno=ENOMEM;return (void*)-1;}
    cursor=(uintptr_t)next;return (void*)old;
}
