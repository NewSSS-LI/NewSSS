#include "mock.h"
#include "../lea.h"
#include "../persist.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
volatile LeaMonitor MON;
struct Reverse reverse,*virtualSliceMapPtr=&reverse;
struct Blocks blocks,*virtualBlockMapPtr=&blocks;
struct Dies dies,*virtualDieMapPtr=&dies;
struct Rows rows,*rowAddrDependencyTablePtr=&rows;
#define rev(i) reverse.virtualSlice[i].logicalSliceAddr
static unsigned truth[LSAS],step;
extern volatile unsigned repo_hits,repo_reads,repo_fallbacks,repo_neighbor_hits,corrected_pages;
static unsigned char spare[1024][SPARE_BYTES];
static int window_phase;
void mock_transfer(unsigned v,unsigned op,int raw,uint8_t *buf){
    assert(v<LSAS&&op==REQ_CODE_READ&&!raw);
    memset(buf,v,PAGE_BYTES);
    if(window_phase){
        assert(v<1024);
        memcpy(buf+PAGE_BYTES,spare[v],SPARE_BYTES);
    }else seal(buf+PAGE_BYTES,buf,DATA_MAGIC,rev(v),v,1);
}
int mock_blank(unsigned v){abort();}
void PutToFbList(unsigned d,unsigned b){abort();}
void PutToGcVictimList(unsigned d,unsigned b,unsigned n){abort();}
unsigned queue_copy(unsigned d,unsigned b,unsigned x,unsigned v){abort();}

static unsigned char frames[FRAMES][4096];
static int put(void*ctx,const uint8_t*p,uint16_t n,uint32_t*k){
    assert(*k<FRAMES&&n<=4096);memcpy(frames[*k],p,n);return 0;
}
static int get(void*ctx,uint32_t k,uint8_t*p,uint16_t n){
    assert(k<FRAMES&&n<=4096);memcpy(p,frames[k],n);return 0;
}
_Noreturn void mock_halt(unsigned err){fprintf(stderr,"fail %u at %u\\n",err,step);abort();}
static void verify(unsigned x){
    unsigned v=lookup_page(x);
    if(v!=truth[x]){fprintf(stderr,"mismatch x=%u expected=%u actual=%u step=%u\n",x,truth[x],v,step);abort();}
}
int main(void){
    setbuf(stdout,NULL);lea_init();start_index((lm_store){NULL,put,get});
    for(unsigned i=0;i<LSAS;i++){rev(i)=truth[i]=i;lea_put(i,i,0);}
    lea_flush();for(unsigned i=0;i<LSAS;i++)verify(i);
    puts("PASS 8388608 sequential addresses");
    /* Swap the selected page with a second allocated VSA, like a relocation.
       The oracle gives every LSA a unique physical address at full occupancy. */
    uint32_t state=0x6ac39e17;
    for(step=0;step<10000000;step++){
        state^=state<<13;state^=state>>17;state^=state<<5;
        unsigned x=state&(LSAS-1),v=step&(LSAS-1),y=rev(v),old=truth[x];
        verify(x);
        if(y!=x){truth[y]=old;rev(old)=y;lea_put(y,old,1);}
        truth[x]=v;rev(v)=x;lea_put(x,v,0);
        if(step%250000==0)printf("step %u live %u fixes %u\n",step,MON.live,corrected_pages);
    }
    lea_flush();for(unsigned i=0;i<LSAS;i++)verify(i);
    assert(!MON.fail&&!MON.wrong);
    assert(!MON.miss&&MON.updates==LSAS+step+MON.gc);
    printf("mapping checks=%u pending=%u matched=%u miss=%u wrong=%u fail=%u natural corrections=%u\\n",
        MON.reads,MON.pending,MON.matched,MON.miss,MON.wrong,MON.fail,corrected_pages);
    close_index();
    printf("PASS %u random writes, %u relocations, 8388608 final checks\n",step,MON.gc);

    /* Independent stress of the real OOB resolver. Keep all 1024 spare
       images, reconstitute only the deterministic data bytes on read. */
    window_phase=1;
    memset(&reverse,255,sizeof reverse);
    for(unsigned i=0;i<1024;i++)rev(i)=1023-i;
    uint8_t page[PAGE_BYTES];
    for(unsigned i=0;i<1024;i++){
        memset(page,i,PAGE_BYTES);record_page(spare[i],1023-i,i);
    }
    unsigned hits=repo_hits,reads=repo_reads,neighbors=repo_neighbor_hits;
    unsigned fall=repo_fallbacks,corrected=corrected_pages,errors=0,center=0;
    state=0xd12739a5;
    for(step=0;step<10000000;step++){
        state^=state<<13;state^=state>>17;state^=state<<5;
        if(step%64==0)center=8+state%1008;
        unsigned actual=center-4+(state>>8)%9;
        int delta=(int)((state>>16)%9)-4;
        errors+=delta!=0;
        unsigned result=resolve_page(1023-actual,(int)actual+delta);
        if(result!=actual){fprintf(stderr,"OOB mismatch %u %u %u\n",step,actual,result);abort();}
    }
    assert(corrected_pages-corrected==errors&&repo_hits>hits&&repo_neighbor_hits>neighbors&&repo_fallbacks>fall);
    assert(repo_reads-reads==repo_neighbor_hits-neighbors+2*(repo_fallbacks-fall));
    printf("PASS %u OOB lookups, injected=%u corrected=%u fifo=%u neighbors=%u fallback=%u reads=%u\n",
        step,errors,corrected_pages-corrected,repo_hits-hits,repo_neighbor_hits-neighbors,repo_fallbacks-fall,repo_reads-reads);
    return 0;
}
