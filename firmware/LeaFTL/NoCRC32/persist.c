#ifdef BOARD
#include "memory_map.h"
#else
#include "tests/mock.h"
#include <stdio.h>
#endif
#include "lea.h"
#include "profile.h"
#include "persist.h"
#include "repo_oob.h"
#include <string.h>
#include <stdlib.h>

#define REV(v) virtualSliceMapPtr->virtualSlice[v].logicalSliceAddr
#define BLOCK(d,b) virtualBlockMapPtr->block[d][b]
#ifdef BOARD
#define SCRATCH ((uint8_t*)0x16000000u)
#else
static uint8_t SCRATCH[20000];
#endif
#define EXTRA (SCRATCH+PAGE_BYTES)
#define DATA_BLOCKS (USER_BLOCKS_PER_DIE-16)
static uint32_t meta[META_BLOCKS];
static uint64_t clock_id;
static uint64_t *best;
static unsigned *winner;
static void release_scan(void){
    free(best);free(winner);best=NULL;winner=NULL;
}
static OobHistory history;
static struct {unsigned v,x;} plan[256];
static unsigned planned;
volatile unsigned repo_hits,repo_reads,repo_fallbacks,repo_neighbor_hits;
void clear_plan(void){planned=0;}
#ifdef BOARD
/* Peek at the round-robin allocator without reserving pages. Stop at any
   block rollover: GC may change the following physical addresses. */
void plan_neighbors(const unsigned *order,unsigned n){
    unsigned pages[USER_DIES],blocks[USER_DIES];
    planned=0;
    for(unsigned d=0;d<USER_DIES;d++){
        blocks[d]=virtualDieMapPtr->die[d].currentBlock;
        pages[d]=BLOCK(d,blocks[d]).currentPage;
    }
    for(unsigned i=0;i<n&&i<256;i++){
        unsigned d=(sliceAllocationTargetDie+i)%USER_DIES;
        if(pages[d]>=PAGES)break;
        plan[i].v=Vorg2VsaTranslation(d,blocks[d],pages[d]);
        pages[d]++;
        plan[i].x=dataBufMapPtr->dataBuf[order[i]].logicalSliceAddr;
        planned++;
    }
}
#endif
void forget_page(unsigned v){
    REV(v)=LSA_NONE;
}
void publish_page(unsigned x,unsigned v,int gc){
    if(v>=LSAS||REV(v)!=LSA_NONE)halt_ftl(36);
    lea_put(x,v,gc);
    if(MON.fail)halt_ftl(MON.fail);
    REV(v)=x;
}
static unsigned data_gc_runs;
void relocate_block(unsigned d,unsigned b){
    data_gc_runs++;
    if(d>=USER_DIES||b>=DATA_BLOCKS||BLOCK(d,b).bad||BLOCK(d,b).free)halt_ftl(37);
    unsigned order[PAGES],n=0;
    for(unsigned i=0;i<PAGES;i++){
        unsigned v=Vorg2VsaTranslation(d,b,i),x=REV(v);
        if(x==LSA_NONE)continue;
        if(lookup_page(x)!=v)halt_ftl(34);
        unsigned j=n++;
        while(j && REV(order[j-1])>x){order[j]=order[j-1];j--;}
        order[j]=v;
    }
    if(n+BLOCK(d,b).invalidSliceCnt!=PAGES)halt_ftl(38);
    for(unsigned i=0;i<n;i++){
        unsigned v=order[i],x=REV(v);
        unsigned dest=queue_copy(d,b,x,v);
        forget_page(v);publish_page(x,dest,1);
    }
    SyncAllLowLevelReqDone();
    lea_flush();
    if(MON.fail)halt_ftl(MON.fail);
}
volatile unsigned recovered_pages,corrected_pages,verified_pages,scan_vsa;
static unsigned faults,last_x,last_y,last_kind,fault_expected,fault_observed;
#ifdef BOARD
unsigned long long ticks[N_TIMES];
static volatile LeaMonitor runtime_stats;
volatile LeaMonitor *active_mon=&BOOT_MON;
void isolate_runtime_stats(void){
    runtime_stats=BOOT_MON;
    active_mon=&runtime_stats;
}
/* Never depend on linker addresses or debugger access to cached .bss.
   Payload words, IEEE CRC, and sequence are all in reserved uncached DDR. */
void publish_stats(void){
    extern volatile unsigned map_gc_runs;
    static uint32_t seq;
    volatile uint32_t *out=(volatile uint32_t*)0x00e00000;
    /* Keep the old address as a read-only compatibility mirror after boot. */
    if(active_mon!=&BOOT_MON)BOOT_MON=runtime_stats;
    uint32_t v[]={0x4c535432,MON.stage,MON.fail,MON.reads,MON.pending,
        MON.matched,MON.wrong,MON.miss,MON.updates,MON.gc,verified_pages,
        corrected_pages,map_reads,repo_reads,scan_vsa,recovered_pages,
        faults,last_kind,last_x,last_y,fault_expected,fault_observed,MON.gate,MON.ids,
        *(volatile unsigned*)(XPAR_GLOBAL_TIMER_BASEADDR+8)&1u,tick(),
        ticks[0],ticks[0]>>32,ticks[1],ticks[1]>>32,ticks[2],ticks[2]>>32,
        ticks[3],ticks[3]>>32,ticks[4],ticks[4]>>32,0,0,0,data_gc_runs,map_gc_runs,map_moves,map_writes};
    _Static_assert(sizeof v==172,"stat layout");
    out[0]=seq+1;
    asm volatile("dmb sy":::"memory");
    for(unsigned i=0;i<43;i++)out[1+i]=v[i];
    out[44]=checksum(v,sizeof v);
    asm volatile("dsb sy":::"memory");
    seq+=2;out[0]=seq;
    asm volatile("dsb sy":::"memory");
}
#endif
void halt_ftl(unsigned code){
    MON.fail=code;MON.stage=0xee;
    #ifdef BOARD
    publish_stats();for(;;){}
#else
    release_scan();mock_halt(code);
#endif
}
static void transfer(unsigned v,unsigned op,int raw){
#ifndef BOARD
    mock_transfer(v,op,raw,SCRATCH);
#else
    unsigned slot=GetFromFreeReqQ();
    P_SSD_REQ_FORMAT r=&reqPoolPtr->reqPool[slot];
    r->reqType=REQ_TYPE_NAND;r->reqCode=op;
    r->reqOpt.nandAddr=REQ_OPT_NAND_ADDR_VSA;
    r->reqOpt.dataBufFormat=REQ_OPT_DATA_BUF_ADDR;
    r->reqOpt.nandEcc=raw?REQ_OPT_NAND_ECC_OFF:REQ_OPT_NAND_ECC_ON;
    r->reqOpt.nandEccWarning=REQ_OPT_NAND_ECC_WARNING_ON;
    r->reqOpt.rowAddrDependencyCheck=REQ_OPT_ROW_ADDR_DEPENDENCY_NONE;
    r->reqOpt.blockSpace=REQ_OPT_BLOCK_SPACE_MAIN;
    r->dataBufInfo.addr=(unsigned)SCRATCH;
    r->nandInfo.virtualSliceAddr=v;
    SelectLowLevelReqQ(slot);
    SyncAllLowLevelReqDone();
#endif
}
#ifdef BOARD
/* Round-trip on one validated, freshly erased mapping block only.
   Clear DMA buffers between commands to detect missing spare transfers. */
static void probe_spare(void){
    Tag tag;
    unsigned v=meta[0];
    for(unsigned i=0;i<PAGE_BYTES;i++)SCRATCH[i]=(uint8_t)(i*37u+11);
    seal(EXTRA,SCRATCH,MAP_MAGIC,0,v,1);
    transfer(v,REQ_CODE_WRITE,0);
    memset(SCRATCH,0,PAGE_BYTES+SPARE_BYTES);
    transfer(v,REQ_CODE_READ,0);
    if(!inspect(&tag,EXTRA,SCRATCH,MAP_MAGIC,v)||tag.logical||generation(&tag)!=1)halt_ftl(39);
    for(unsigned i=0;i<PAGE_BYTES;i++)if(SCRATCH[i]!=(uint8_t)(i*37u+11))halt_ftl(40);
    for(unsigned i=0;i<16;i++)if(EXTRA[i]!=255)halt_ftl(41);
    transfer(v,REQ_CODE_ERASE,0);
}
#endif
static unsigned physical(unsigned k){return meta[k/PAGES]+(k%PAGES)*USER_DIES;}
static void erase_meta(unsigned b){transfer(meta[b],REQ_CODE_ERASE,0);}
static void frame_io(unsigned k,int write,void *p,void *s){
    if(write){
        memcpy(SCRATCH,p,PAGE_BYTES);memcpy(EXTRA,s,SPARE_BYTES);
        transfer(physical(k),REQ_CODE_WRITE,0);
    }else{
        transfer(physical(k),REQ_CODE_READ,0);
        memcpy(p,SCRATCH,PAGE_BYTES);memcpy(s,EXTRA,SPARE_BYTES);
    }
}
/* Optional physical representation for the non-MemOpt list. Keep the
   recovery tag intact. A missing or stale list is never authoritative. */
typedef struct {uint32_t id,source,lpn[OOB_COUNT],crc;} Window;
enum { WINDOW_OFF=44, WINDOW_ID=0x314e4252 };
_Static_assert(WINDOW_OFF+sizeof(Window)<=SPARE_BYTES,"spare capacity");
void record_page(void *s,unsigned x,unsigned y){
    if(x>=LSAS||y>=LSAS||Vsa2VblockTranslation(y)>=DATA_BLOCKS||++clock_id==0)halt_ftl(20);
    MEASURE(SEAL_TIME,seal(s,NULL,DATA_MAGIC,x,y,clock_id));
    Window w={.id=WINDOW_ID,.source=y};
    for(int i=0;i<OOB_COUNT;i++){
        int64_t v=(int64_t)y+i-OOB_CONTEXT;
        w.lpn[i]=(v>=0&&v<LSAS&&v/256==y/256)?REV(v):LSA_NONE;
    }
    for(unsigned i=0;i<planned;i++){
        int diff=(int)plan[i].v-(int)y;
        if(diff>=-OOB_CONTEXT&&diff<=OOB_CONTEXT&&plan[i].v/256==y/256)
            w.lpn[OOB_CONTEXT+diff]=plan[i].x;
    }
    w.lpn[OOB_CONTEXT]=x;w.crc=checksum(&w,offsetof(Window,crc));
    memcpy((uint8_t*)s+WINDOW_OFF,&w,sizeof w);
}

int check_data_tag(void *s,unsigned x,unsigned y){
    Tag t;
    int bad=!inspect_header(&t,s,DATA_MAGIC,y);
    if(bad||t.logical!=x){
        faults++;last_x=x;last_y=y;
        unsigned crc=checksum(&t,offsetof(Tag,header_crc));
        last_kind=bad?1:2;
        fault_expected=bad?t.header_crc:x;fault_observed=bad?crc:t.logical;
        return 0;
    }
    verified_pages++;return 1;
}
void verify_tag(void *s,unsigned x,unsigned y){
    if(!check_data_tag(s,x,y))halt_ftl(21);
}
static unsigned find_current(unsigned x,int64_t src){
    if(src<0||src>=LSAS)return LSA_NONE;
    /* Live reverse entries are unique. Keep the upstream search window. */
    if(REV((unsigned)src)==x)return (unsigned)src;
    for(int i=-OOB_RADIUS;i<=OOB_RADIUS;i++){
        if(!i)continue;
        int64_t v=src+i;
        if(v>=0&&v<LSAS&&REV(v)==x)return (unsigned)v;
    }
    return LSA_NONE;
}
static int source_has(unsigned source,unsigned x,unsigned actual){
    if(source>=LSAS||REV(source)==LSA_NONE||!covered(source,actual))return 0;
    transfer(source,REQ_CODE_READ,0);repo_reads++;
    verify_tag(EXTRA,REV(source),source);
    Window w;memcpy(&w,EXTRA+WINDOW_OFF,sizeof w);
    return w.id==WINDOW_ID&&w.source==source&&w.crc==checksum(&w,offsetof(Window,crc))&&
        w.lpn[OOB_CONTEXT+(int)actual-(int)source]==x&&REV(actual)==x;
}
unsigned resolve_page(unsigned x,int64_t guess){
    if(x>=LSAS||guess < -OOB_RADIUS||guess>=(int64_t)LSAS+OOB_RADIUS)halt_ftl(22);
    unsigned actual=find_current(x,guess);
    int64_t source=guess;
    if(actual==LSA_NONE&&guess>=0&&guess<LSAS){
        source=adjacent_source((unsigned)guess);
        actual=find_current(x,source);
    }
    /* Out-of-media predictions are possible at the two ends after rounding. */
    if(guess<0||guess>=LSAS){
        source=guess<0?0:LSAS-1;actual=find_current(x,source);
    }
    if(actual==LSA_NONE){MON.wrong++;halt_ftl(22);}
    int hit=history_hit(&history,actual);
    if(guess>=0&&guess<LSAS&&source==guess)remember_source(&history,(unsigned)guess);
    if(hit)repo_hits++;
    if(actual!=guess){
        if(!hit){
            SyncAllLowLevelReqDone();
            if(source_has((unsigned)source,x,actual))repo_neighbor_hits++;
            else{
                /* Old tag, batch edge, or recycled neighbor: verify the target. */
                transfer(actual,REQ_CODE_READ,0);repo_reads++;repo_fallbacks++;
                verify_tag(EXTRA,x,actual);
            }
        }
        corrected_pages++;
    }
    return actual;
}
static int blank(unsigned v){
#ifndef BOARD
    if(mock_blank(v))return 1;
#endif
    transfer(v,REQ_CODE_READ,1);
    _Static_assert((PAGE_BYTES+1664u)%4==0,"raw page alignment");
    for(unsigned i=0;i<PAGE_BYTES+1664u;i+=4){
        uint32_t word;memcpy(&word,SCRATCH+i,4);
        if(word!=UINT32_MAX)return 0;
    }
    return 1;
}
static void scan_block(unsigned d,unsigned b,uint64_t *best,unsigned *winner){
    P_VIRTUAL_BLOCK_ENTRY e=&BLOCK(d,b);
    int is_meta=b>=DATA_BLOCKS;
    if(e->bad){if(is_meta)halt_ftl(23);return;}
    if(is_meta)meta[(b-DATA_BLOCKS)*USER_DIES+d]=Vorg2VsaTranslation(d,b,0);
    int gap=0;
    for(unsigned i=0;i<PAGES;i++){
        unsigned v=Vorg2VsaTranslation(d,b,i);
        scan_vsa=v;
        if(blank(v)){gap=1;continue;}
        if(gap)halt_ftl(24);
        transfer(v,REQ_CODE_READ,0);
        Tag t;
        if(!inspect(&t,EXTRA,SCRATCH,is_meta?MAP_MAGIC:DATA_MAGIC,v))halt_ftl(25);
        if(is_meta){if(t.logical>=FRAMES)halt_ftl(26);continue;}
        unsigned x=t.logical;
        uint64_t g=generation(&t);
        if(x>=LSAS||g==best[x])halt_ftl(27);
        if(g>clock_id)clock_id=g;
        if(g>best[x]){
            if(best[x])REV(winner[x])=LSA_NONE;
            best[x]=g;winner[x]=v;REV(v)=x;
        }
        e->currentPage++;
    }
    if(is_meta){e->free=0;return;}
    if(!e->currentPage){PutToFbList(d,b);return;}
    e->free=0;
    e->prevBlock=e->nextBlock=BLOCK_NONE;
    e->invalidSliceCnt=PAGES-e->currentPage;
    rowAddrDependencyTablePtr->block[Vdie2PchTranslation(d)][Vdie2PwayTranslation(d)][b].permittedProgPage=e->currentPage;
}
#if defined(BOARD) && defined(PIPELINE_FRESH)
extern void ReadBadBlockTable(unsigned *,unsigned);
extern void EraseUserBlockSpace(void);
#define STATUS ((volatile unsigned*)0xf00100)
static uint8_t seen[USER_DIES][TOTAL_BLOCKS_PER_DIE_DEF];
static void verify_bbt(void){
    unsigned addrs[USER_DIES],stride=PAGE_BYTES+SPARE_BYTES;
    for(unsigned d=0;d<USER_DIES;d++){
        addrs[d]=0x15000000+d*stride;
        memset((void*)addrs[d],0xa5,stride);
    }
    ReadBadBlockTable(addrs,stride);
    for(unsigned d=0;d<USER_DIES;d++){
        if(memcmp((void*)addrs[d],(void*)(RESERVED_DATA_BUFFER_BASE_ADDR+d*stride),TOTAL_BLOCKS_PER_DIE))halt_ftl(55);
    }
    STATUS[5]++;
}
void mount_media(void){
    memset((void*)STATUS,0,64);
    STATUS[0]=0x42425431;
    if(USER_DIES!=16||LUNS_PER_DIE!=1||TOTAL_BLOCKS_PER_DIE!=2096||
       TOTAL_BLOCKS_PER_DIE>TOTAL_BLOCKS_PER_DIE_DEF||USED_PAGES_FOR_BAD_BLOCK_TABLE_PER_DIE!=1)halt_ftl(50);
    for(unsigned d=0;d<USER_DIES;d++){
        unsigned char *bb=(void*)(RESERVED_DATA_BUFFER_BASE_ADDR+d*(PAGE_BYTES+SPARE_BYTES));
        if(bbtInfoMapPtr->bbtInfo[d].phyBlock!=0)halt_ftl(51);
        for(unsigned p=0;p<TOTAL_BLOCKS_PER_DIE;p++){
            if(bb[p]>1)halt_ftl(52);
            STATUS[1]+=bb[p];
        }
        for(unsigned b=0;b<USER_BLOCKS_PER_DIE;b++){
            if(BLOCK(d,b).bad){if(b>=DATA_BLOCKS)halt_ftl(23);continue;}
            unsigned p=phyBlockMapPtr->phyBlock[d][b].remappedPhyBlock;
            if(!p||p>=TOTAL_BLOCKS_PER_DIE||bb[p]||seen[d][p])halt_ftl(53);
            seen[d][p]=1;STATUS[2]++;
            if(b>=DATA_BLOCKS)meta[(b-DATA_BLOCKS)*USER_DIES+d]=Vorg2VsaTranslation(d,b,0);
        }
        STATUS[3]++;
    }
    verify_bbt();
    STATUS[4]=1;MON.stage=0x40;
    while(MON.gate!=0x55455231){}
    MON.gate=0;MON.stage=5;
    EraseUserBlockSpace();
    STATUS[6]=1;verify_bbt();
    MON.stage=0x32;
    probe_spare();STATUS[7]=1;
    for(unsigned d=0;d<USER_DIES;d++){
        unsigned v=meta[d];
        for(unsigned i=0;i<PAGE_BYTES;i++)SCRATCH[i]=(uint8_t)(i*31u+d);
        seal(EXTRA,SCRATCH,MAP_MAGIC,d,v,1);
        for(unsigned i=44;i<196;i++)EXTRA[i]=(uint8_t)(i*17u+d);
        transfer(v,REQ_CODE_WRITE,0);
        memset(SCRATCH,0,PAGE_BYTES+SPARE_BYTES);
        transfer(v,REQ_CODE_READ,0);
        Tag tag;
        if(!inspect(&tag,EXTRA,SCRATCH,MAP_MAGIC,v)||tag.logical!=d)halt_ftl(56);
        for(unsigned i=44;i<196;i++)if(EXTRA[i]!=(uint8_t)(i*17u+d)){STATUS[9]=i;halt_ftl(57);}
        transfer(v,REQ_CODE_ERASE,0);STATUS[8]++;
    }
    verify_bbt();
    for(unsigned d=0;d<USER_DIES;d++)for(unsigned b=0;b<DATA_BLOCKS;b++)
        if(!BLOCK(d,b).bad)PutToFbList(d,b);
    start_index(mapping_store((Backend){physical,frame_io,erase_meta}));
    MON.stage=6;
}

#else
void mount_media(void){
    clock_id=0;memset(&history,0,sizeof history);clear_plan();
    best=calloc(LSAS,sizeof *best);
    winner=malloc(LSAS*sizeof *winner);
    if(!best||!winner)halt_ftl(28);
    MON.stage=0x30;
    for(unsigned b=0;b<USER_BLOCKS_PER_DIE;b++)
        for(unsigned d=0;d<USER_DIES;d++)scan_block(d,b,best,winner);
    release_scan();
    for(unsigned d=0;d<USER_DIES;d++){
        if(virtualDieMapPtr->die[d].freeBlockCnt<=RESERVED_FREE_BLOCK_COUNT)halt_ftl(29);
        for(unsigned b=0;b<DATA_BLOCKS;b++){
            P_VIRTUAL_BLOCK_ENTRY e=&BLOCK(d,b);
            if(e->bad||e->free)continue;
            for(unsigned i=0;i<e->currentPage;i++)
                if(REV(Vorg2VsaTranslation(d,b,i))==LSA_NONE)e->invalidSliceCnt++;
            if(e->invalidSliceCnt)PutToGcVictimList(d,b,e->invalidSliceCnt);
        }
    }
    /* Only a fully validated medium reaches the disposable map area. */
    MON.stage=0x31;
    for(unsigned i=0;i<META_BLOCKS;i++)erase_meta(i);
#ifdef BOARD
    MON.stage=0x32;
    probe_spare();
#endif
    MON.stage=0x33;
    start_index(mapping_store((Backend){physical,frame_io,erase_meta}));
    for(unsigned v=0;v<LSAS;v++)if(REV(v)!=LSA_NONE){
        lea_put(REV(v),v,0);recovered_pages++;
    }
    lea_flush();
    if(MON.fail)halt_ftl(MON.fail);
    MON.stage=6;
}

#endif
