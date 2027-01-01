#include "../media.h"
#include <stdio.h>
#undef NDEBUG
#include <assert.h>
#include <string.h>
/* Sparse model: the tail of each programmed test page must be erased. */
typedef struct {uint8_t data[512],spare[256];int written;} Page;
static Page flash[META_BLOCKS*PAGES];
static unsigned erased,damage;
static unsigned live[FRAMES],next_page[META_BLOCKS];
static int legal(unsigned k){
    return k<META_BLOCKS*PAGES&&!flash[k].written&&next_page[k/PAGES]==k%PAGES;
}
static void clear_media(void){
    memset(flash,0,sizeof flash);
    memset(live,255,sizeof live);
    memset(next_page,0,sizeof next_page);
}
static unsigned address(unsigned k){return 0x700000+k;}
static void io(unsigned k,int wr,void *p,void *s){
    assert(k<META_BLOCKS*PAGES);Page *q=&flash[k];
    if(wr){
        assert(legal(k));
        Tag t;memcpy(&t,(uint8_t*)s+16,sizeof t);
        assert(t.physical==address(k)&&t.logical<FRAMES&&t.magic==MAP_MAGIC);
        live[t.logical]=k;next_page[k/PAGES]++;
        if(k%PAGES)assert(flash[k-1].written);
        memcpy(q->data,p,512);memcpy(q->spare,s,256);q->written=1;
    }else{
        assert(q->written);
        memset(p,255,PAGE_BYTES);memcpy(p,q->data,512);memcpy(s,q->spare,256);
        if(damage)((uint8_t*)p)[0]^=1;
    }
}
static void erase(unsigned b){
    assert(b<META_BLOCKS);
    for(unsigned id=0;id<FRAMES;id++)assert(live[id]/PAGES!=b);
    next_page[b]=0;memset(flash+b*PAGES,0,sizeof(Page)*PAGES);erased++;}
int main(void){
    clear_media();assert(legal(0)&&!legal(1)&&!legal(META_BLOCKS*PAGES));
    Backend dev={address,io,erase};
    lm_store s=mapping_store(dev);
    uint32_t truth[FRAMES]={0};
    for(uint32_t i=0;i<80000;i++){
        uint32_t key=i;
        if(i>=FRAMES)key=2*((i-FRAMES)/2%(FRAMES/2));
        truth[key]=i+1;
        assert(!s.write(0,(uint8_t*)&truth[key],4,&key));
    }
    for(uint32_t i=0;i<FRAMES;i++){
        uint32_t v;assert(!s.read(0,i,(uint8_t*)&v,4)&&v==truth[i]);
    }
    damage=1;uint8_t out[4];assert(s.read(0,0,out,4)!=0);damage=0;
    printf("PASS 80000 frame writes, 32768 latest values, %u reclaimed blocks, %u moves, CRC rejection\n",erased,map_moves);
    assert(erased&&map_moves);
    assert(!legal(0)||!flash[0].written);puts("PASS NAND page order, no double program, no live mapping erased");
    clear_media();s=mapping_store(dev);
    lm_cache*c=lm_create(64,4,s);assert(c);
    for(unsigned i=0;i<4096;i++){
        lm_pair pair={(i%512)*256+i/512,i+8};assert(!lm_update(c,&pair,1));
    }
    for(unsigned i=0;i<4096;i++){
        lm_result r;assert(!lm_lookup(c,(i%512)*256+i/512,&r)&&r.ppa==i+8);
    }
    lm_stats stats;assert(!lm_stats_read(c,&stats)&&stats.reads&&stats.writes);
    printf("PASS tiny LRU: 4096 lookups, %llu loads, %llu evictions\n",(unsigned long long)stats.reads,(unsigned long long)stats.writes);
    lm_close(c);
}
