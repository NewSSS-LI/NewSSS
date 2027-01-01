#include "../media.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
enum {N=24576, K=40, R=32768, W=8192};
typedef struct {unsigned char data[1024],spare[256];unsigned valid;} Slot;
static Slot flash[META_BLOCKS*PAGES];
static unsigned actual[N][K*3],moves,reads,writes,fixes,seed;
static unsigned rnd(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
static unsigned phys(unsigned k){return 0x7f0000+k;}
static void io(unsigned k,int w,void*p,void*s){
    assert(k<META_BLOCKS*PAGES);
    Slot*q=flash+k;
    if(w){
        assert(!q->valid && (! (k%PAGES)||flash[k-1].valid));
        uint16_t n;memcpy(&n,p,2);assert(n<=sizeof q->data);
        q->valid=1;memcpy(q->data,p,sizeof q->data);memcpy(q->spare,s,256);
    }else{
        assert(q->valid);memset(p,255,PAGE_BYTES);
        memcpy(p,q->data,sizeof q->data);memcpy(s,q->spare,256);
    }
}
static void erase(unsigned b){memset(flash+b*PAGES,0,PAGES*sizeof *flash);}
static unsigned key(unsigned id,unsigned j){return id*256+(j/3)*6+(j%3==2?4:j%3);}
static void check(lm_cache*c,unsigned id,unsigned j){
    lm_result r;unsigned x=key(id,j);
    assert(lm_lookup(c,x,&r)==0);
    long long diff=llabs(r.ppa-actual[id][j]);
    if(diff>4||(r.exact&&diff)){fprintf(stderr,"x=%u actual=%u predicted=%lld\n",x,actual[id][j],(long long)r.ppa);abort();}
    fixes+=diff!=0;
}
static void run(unsigned mb){
    memset(flash,0,sizeof flash);seed=0xec9ad324;
    lm_cache*c=lm_create(mb<<20,4,mapping_store((Backend){phys,io,erase}));assert(c);
    unsigned addr=8;
    for(unsigned i=0;i<N;i++)for(unsigned k=0;k<K;k++){
        lm_pair a[3];
        for(unsigned j=0;j<3;j++){unsigned pos=k*3+j;
            actual[i][pos]=addr;a[j]=(lm_pair){key(i,pos),addr++};}
        assert(!lm_update(c,a,3));
    }
#ifdef STEADY
    /* Two full sweeps. After the first pass at 1..8 MiB, every dirty
       seed frame has backing; a second read-only pass must not program. */
    for(unsigned i=0;i<N;i++)check(c,i,2);
    unsigned bw=map_writes,br=map_reads;
    for(unsigned i=0;i<N;i++)check(c,i,1);
    assert(map_writes==bw && map_reads-br==(mb==16?0:N));
#endif
    lm_stats pre,s;assert(!lm_stats_read(c,&pre));fixes=0;
    reads=map_reads;writes=map_writes;moves=map_moves;
    for(unsigned i=0;i<R;i++){
        unsigned id=rnd()%N, j=rnd()%(3*K);
        check(c,id,j);
        if(i%4==0){
            lm_pair a={key(id,j),addr++};
            actual[id][j]=a.ppa;
            assert(!lm_update(c,&a,1));
        }
    }
    assert(!lm_stats_read(c,&s));assert(s.model<=((size_t)mb<<20));
    unsigned mr=map_reads-reads,mw=map_writes-writes,mm=map_moves-moves,err=fixes;
    for(unsigned i=0;i<N;i++)check(c,i,(i*17)%(3*K));
    printf("%u,%zu,%zu,%zu,%zu,%zu,%zu,%llu,%llu,%u,%u,%u,%u,%.6f,%.6f\n",
    mb,s.resident_frames,s.model,s.requested,s.peak_request,s.holes,s.scratch_peak,
    (unsigned long long)(s.hits-pre.hits),(unsigned long long)(s.misses-pre.misses),
    mr,mw,mm,err,1.0+(double)mw/W,1.0+(double)(mr+err)/R);
    assert(mr==s.misses-pre.misses+mm);
    assert(mw==s.dirty_writes-pre.dirty_writes+mm);
    lm_close(c);
}
int main(void){
    setbuf(stdout,NULL);
    puts("MiB,frames,packed_B,requested_B,peak_B,holes_B,scratch_peak_B,hits,misses,map_reads,map_writes,map_moves,corrections,WAF,RAF");
    for(unsigned mb=1;mb<=16;mb*=2)run(mb);
}
