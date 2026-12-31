#include "../media.h"
#include <assert.h>
#include <stdio.h>
static uint32_t reference(const uint8_t *p,unsigned n){
    uint32_t v=UINT32_MAX;
    while(n--){
        v^=*p++;
        for(int i=0;i<8;i++)v=(v>>1)^((v&1)?0xedb88320u:0);
    }
    return ~v;
}
int main(void){
    static uint8_t data[PAGE_BYTES+8],s[SPARE_BYTES];
    uint32_t state=1;
    assert(checksum("123456789",9)==0xcbf43926u);
    for(unsigned i=0;i<sizeof data;i++)data[i]=(state=state*1664525u+1013904223u)>>24;
    for(unsigned k=0;k<8;k++){
        uint8_t *p=data+k;
        for(unsigned n=0;n<=512;n++)assert(checksum(p,n)==reference(p,n));
        for(unsigned n=PAGE_BYTES-8;n<=PAGE_BYTES;n++)assert(checksum(p,n)==reference(p,n));
        Tag t;
        seal(s,p,MAP_MAGIC,23,17,1);
        assert(inspect(&t,s,p,MAP_MAGIC,17)&&t.map_crc_or_marker==reference(p,PAGE_BYTES));
        p[0]^=1;
        assert(inspect_header(&t,s,MAP_MAGIC,17)&&!inspect(&t,s,p,MAP_MAGIC,17));
        s[20]^=1;assert(!inspect_header(&t,s,MAP_MAGIC,17));
    }
    puts("PASS IEEE CRC32, 4176 alignment/length comparisons, map page and header faults");
}
