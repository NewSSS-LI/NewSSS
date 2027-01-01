#include "media.h"
#include "profile.h"
#include <string.h>
#include <limits.h>
_Static_assert(sizeof(Tag)==28,"wire format");
/* Serialized firmware scheduler. Reflected IEEE CRC, same wire bytes. */
static uint32_t table[8][256];
static uint32_t direct_crc(const void *data,unsigned n){
    if(!table[0][1]){
        for(unsigned i=0;i<256;i++){
            uint32_t v=i;
            for(int j=0;j<8;j++)v=(v>>1)^((v&1)?0xedb88320u:0);
            table[0][i]=v;
        }
        for(unsigned k=1;k<8;k++)for(unsigned i=0;i<256;i++){
            uint32_t v=table[k-1][i];
            table[k][i]=table[0][v&255]^(v>>8);
        }
    }
    const uint8_t *p=data;
    uint32_t v=UINT32_MAX;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    while(n && ((uintptr_t)p&7)){
        v=table[0][(v^*p++)&255]^(v>>8);n--;
    }
    /* LDM on aligned normal/strongly ordered buffers. No cache aliases. */
    while(n>=16){
        uint32_t a,b,c,d;
#if defined(BOARD) && defined(__arm__)
        register uint32_t w0 asm("r4"),w1 asm("r5"),w2 asm("r6"),w3 asm("r7");
        asm volatile("ldmia %4, {%0,%1,%2,%3}" : "=r"(w0),"=r"(w1),"=r"(w2),"=r"(w3) : "r"(p) : "memory");
        a=w0;b=w1;c=w2;d=w3;
#else
        memcpy(&a,p,4);memcpy(&b,p+4,4);memcpy(&c,p+8,4);memcpy(&d,p+12,4);
#endif
        a^=v;
        v=table[7][a&255]^table[6][(a>>8)&255]^table[5][(a>>16)&255]^table[4][a>>24]
         ^table[3][b&255]^table[2][(b>>8)&255]^table[1][(b>>16)&255]^table[0][b>>24];
        a=c^v;b=d;
        v=table[7][a&255]^table[6][(a>>8)&255]^table[5][(a>>16)&255]^table[4][a>>24]
         ^table[3][b&255]^table[2][(b>>8)&255]^table[1][(b>>16)&255]^table[0][b>>24];
        p+=16;n-=16;
    }
    while(n>=8){
        uint32_t a,b;
        memcpy(&a,__builtin_assume_aligned(p,8),4);
        memcpy(&b,p+4,4);
        a^=v;
        v=table[7][a&255]^table[6][(a>>8)&255]^table[5][(a>>16)&255]^table[4][a>>24]
         ^table[3][b&255]^table[2][(b>>8)&255]^table[1][(b>>16)&255]^table[0][b>>24];
        p+=8;n-=8;
    }
#endif
    while(n--)v=table[0][(v^*p++)&255]^(v>>8);
    return ~v;
}
uint32_t checksum(const void *data,unsigned n){return direct_crc(data,n);}
/* LEA3 preserves the tag length and neighbor offsets. Only mapping pages
   carry a payload CRC. A LEA2 data tag must never pass a LEA3 scan. */
#define NO_PAYLOAD_CRC 0x334f4e50u
void seal(void *spare,const void *page,unsigned magic,unsigned x,unsigned y,uint64_t gen){
    Tag t={magic,x,y,(uint32_t)gen,(uint32_t)(gen>>32),magic==DATA_MAGIC?NO_PAYLOAD_CRC:checksum(page,PAGE_BYTES),0};
    t.header_crc=checksum(&t,offsetof(Tag,header_crc));
    memset(spare,255,SPARE_BYTES);
    memcpy((uint8_t*)spare+16,&t,sizeof t);
}
uint64_t generation(const Tag*t){return ((uint64_t)t->high<<32)|t->low;}
int inspect_header(Tag*t,const void *spare,unsigned magic,unsigned y){
    memcpy(t,(const uint8_t*)spare+16,sizeof *t);
    return (magic==MAP_MAGIC || (magic==DATA_MAGIC && t->map_crc_or_marker==NO_PAYLOAD_CRC)) && t->magic==magic && t->physical==y && generation(t)!=0 &&
        t->header_crc==checksum(t,offsetof(Tag,header_crc));
}
int inspect(Tag*t,const void *spare,const void *page,unsigned magic,unsigned y){
    return inspect_header(t,spare,magic,y) &&
        (magic==DATA_MAGIC || t->map_crc_or_marker==checksum(page,PAGE_BYTES));
}

/* GTD keys are stable frame numbers. One erased block is always held
   back for copying the least occupied victim. The index is disposable:
   data OOB is authoritative across a controller restart. */
static Backend dev;
static uint32_t pos[FRAMES],tail;
static uint16_t owner[META_BLOCKS*PAGES],live[META_BLOCKS];
static unsigned spare_block;
static uint8_t page[PAGE_BYTES],oob[SPARE_BYTES];
volatile uint32_t map_reads,map_writes,map_moves;
static int load(unsigned slot,unsigned id){
    Tag t;
    dev.io(slot,0,page,oob); map_reads++;
    return inspect(&t,oob,page,MAP_MAGIC,dev.physical(slot)) && t.logical==id;
}
static void append(unsigned id){
    unsigned k=tail++;
    seal(oob,page,MAP_MAGIC,id,dev.physical(k),1);
    dev.io(k,1,page,oob); map_writes++;
    if(pos[id]!=UINT32_MAX) live[pos[id]/PAGES]--;
    owner[k]=id; pos[id]=k; live[k/PAGES]++;
}
volatile unsigned map_gc_runs;
static int reclaim(void){
    map_gc_runs++;
    unsigned b=0;
    while(b==spare_block)b++;
    for(unsigned j=0;j<META_BLOCKS;j++)
        if(j!=spare_block && live[j]<live[b])b=j;
    if(live[b]==PAGES)return -1;
    tail=spare_block*PAGES;
    for(unsigned k=b*PAGES;k<(b+1)*PAGES;k++){
        unsigned id=owner[k];
        if(id>=FRAMES || pos[id]!=k)continue;
        if(!load(k,id))return -1;
        append(id); map_moves++;
    }
    if(live[b])return -1;
    dev.erase(b); spare_block=b;
    memset(owner+b*PAGES,255,PAGES*sizeof *owner);
    return 0;
}
static unsigned recycling,buffered=UINT32_MAX;
static int save_frame(void *ctx,const uint8_t *bytes,uint16_t n,uint32_t *key){
    (void)ctx;
    buffered=UINT32_MAX;
    if(*key>=FRAMES || n<2 || n>PAGE_BYTES)return -1;
    if(tail==spare_block*PAGES || (recycling && tail%PAGES==0)){
        recycling=1;
        if(reclaim())return -1;
    }
    memset(page,255,sizeof page);memcpy(page,bytes,n);
    append(*key);return 0;
}
static int read_frame(void *ctx,uint32_t key,uint8_t *bytes,uint16_t n){
    (void)ctx;
    /* fetch reads a 2-byte header and immediately requests the full frame.
       Reuse the verified page once. All writes invalidate this token. */
    unsigned prior=buffered;buffered=UINT32_MAX;
    if(key>=FRAMES||pos[key]==UINT32_MAX||n>PAGE_BYTES)return -1;
    if((prior!=key||n==2)&&!load(pos[key],key))return -1;
    if(n==2)buffered=key;
    memcpy(bytes,page,n);return 0;
}
lm_store mapping_store(Backend backend){
    dev=backend; buffered=UINT32_MAX; tail=recycling=0; spare_block=META_BLOCKS-1;
    memset(pos,255,sizeof pos);memset(owner,255,sizeof owner);memset(live,0,sizeof live);
    return (lm_store){0,save_frame,read_frame};
}
