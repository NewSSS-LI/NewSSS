#include "lea.h"
#include "memory.h"
#include "persist.h"
static lm_cache*idx;
void start_index(lm_store store){
    idx=lm_create(4u<<20,4,store);
    if(!idx)halt_ftl(3);
}
static lm_pair buf[256];
static unsigned count;
void close_index(void){
    lm_close(idx);idx=NULL;
}
void lea_init(void){
    close_index();
    count=0;
    MON=(LeaMonitor){.magic=0x4c504b31,.stage=1};
#ifdef BOARD
    /* Exercise the ARM load path before any NAND modification. */
    static const uint8_t probe[] __attribute__((aligned(16)))="123456789123456789";
    if(checksum(probe,18)!=0x4b837ae4u)halt_ftl(44);
#endif
    idx=lm_create(64u<<20,4,(lm_store){0});
    if(!idx){MON.fail=1;return;}
    /* Exercise the target's FP16, heap and index before any flash change. */
    lm_pair a[]={{0,101},{2,102},{4,103}};
    lm_result result;
    if(lm_update(idx,a,3)||lm_lookup(idx,2,&result)||result.ppa!=102){
        MON.fail=2;return;
    }
    lm_close(idx);
    idx=NULL;
    MON.stage=2;
}
void lea_flush(void){
    if(!count||MON.fail)return;
    for(unsigned i=0,j;i<count;i=j){
        for(j=i+1;j<count&&buf[j].ppa==buf[j-1].ppa+1;j++);
        if(lm_update(idx,buf+i,j-i)){MON.fail=4;return;}
        MON.groups++;
    }
    count=0;MON.batches++;
    if(MON.batches%250==0 && lm_compact(idx,1)){MON.fail=5;return;}
    if((MON.batches&63)==1){
        lm_stats s;
        if(lm_stats_read(idx,&s)){MON.fail=6;return;}
        MON.used=s.model;MON.live=s.requested;
    }
}
void lea_put(uint32_t x,uint32_t y,int gc){
    if(MON.fail)return;
    if(x>=LSAS||y>=LSAS){MON.fail=7;return;}
    y+=8; /* reserve low predictions including the zero sentinel */
    MON.updates++;if(gc)MON.gc++;
    unsigned i=0;
    while(i<count&&buf[i].lpa<x)i++;
    if(i<count&&buf[i].lpa==x){buf[i].ppa=y;return;}
    for(unsigned j=count;j>i;j--)buf[j]=buf[j-1];
    buf[i]=(lm_pair){x,y};
    if(++count==256)lea_flush();
}
unsigned lookup_page(unsigned x){
    if(MON.fail)halt_ftl(MON.fail);
    MON.reads++;
    unsigned lo=0,hi=count;
    while(lo<hi){
        unsigned mid=(lo+hi)/2;
        if(buf[mid].lpa<x)lo=mid+1;else hi=mid;
    }
    unsigned i=lo;
    if(i<count && buf[i].lpa==x){
        MON.pending++;return buf[i].ppa-8;
    }
    lm_result r;
    int rc=lm_lookup(idx,x,&r);
    if(rc<0)halt_ftl(8);
    if(rc){MON.miss++;return UINT32_MAX;}
    unsigned v;
    if(r.exact){
        if(r.ppa<8||r.ppa>=LSAS+8)halt_ftl(22);
        v=(unsigned)(r.ppa-8);
    }else v=resolve_page(x,r.ppa-8);
    MON.matched++;return v;
}
