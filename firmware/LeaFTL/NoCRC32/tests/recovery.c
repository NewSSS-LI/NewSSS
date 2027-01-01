#include "mock.h"
#include "../persist.h"
#include "../lea.h"
#include <stdio.h>
#undef NDEBUG
#include <assert.h>
#include <setjmp.h>
#include <string.h>
volatile LeaMonitor MON;
struct Reverse reverse,*virtualSliceMapPtr=&reverse;
struct Blocks blocks,*virtualBlockMapPtr=&blocks;
struct Dies dies,*virtualDieMapPtr=&dies;
struct Rows rows,*rowAddrDependencyTablePtr=&rows;
static uint8_t data[8192][PAGE_BYTES+SPARE_BYTES];
static int present[8192];
static unsigned erases,expected;
static jmp_buf abort_test;
_Noreturn void mock_halt(unsigned code){
    if(code!=expected){fprintf(stderr,"unexpected stop %u\n",code);abort();}
    longjmp(abort_test,1);
}
int mock_blank(unsigned v){return v>=8192||!present[v];}
void mock_transfer(unsigned v,unsigned op,int raw,uint8_t *buf){
    (void)raw;
    if(op==REQ_CODE_ERASE){assert(v>=2032*4096);erases++;return;}
    assert(op==REQ_CODE_READ&&!mock_blank(v));
    memcpy(buf,data[v],sizeof data[v]);
}
void PutToFbList(unsigned d,unsigned b){assert(b<2032);dies.die[d].freeBlockCnt++;}
void PutToGcVictimList(unsigned d,unsigned b,unsigned n){assert(d<16&&b<2032&&n<=256);}
static void reset(void){
    memset(&reverse,255,sizeof reverse);memset(&blocks,0,sizeof blocks);
    memset(&dies,0,sizeof dies);memset(&rows,0,sizeof rows);
    lea_init();assert(!MON.fail);
}
static void seed(unsigned x,unsigned v,uint64_t g){
    present[v]=1;memset(data[v],v,PAGE_BYTES);
    seal(data[v]+PAGE_BYTES,data[v],DATA_MAGIC,x,v,g);
}
static void reject(unsigned code){
    expected=code;reset();
    if(!setjmp(abort_test)){mount_media();abort();}
    assert(erases==0);
}
static unsigned copies,cut_at;
static jmp_buf power_cut;
unsigned queue_copy(unsigned d,unsigned b,unsigned x,unsigned v){
    assert(d==0&&b==0&&x==v&&x==copies*16);
    unsigned dest=4096+copies++*16;
    assert(!present[dest]&&(dest==4096||present[dest-16]));
    assert(dest/4096!=v/4096);
    verify_tag(data[v]+PAGE_BYTES,x,v);
    memcpy(data[dest],data[v],PAGE_BYTES);present[dest]=1;
    record_page(data[dest]+PAGE_BYTES,x,dest);
    if(cut_at&&copies==cut_at)longjmp(power_cut,1);
    return dest;
}
static void power_cases(void){
    /* Before first program, after an overwrite and with a torn page. */
    seed(0,0,7);reset();mount_media();assert(lookup_page(0)==0);
    seed(0,16,8);reset();mount_media();assert(lookup_page(0)==16);
    erases=0;data[16][PAGE_BYTES+30]^=1;reject(25);
    assert(!erases&&data[0][0]==0);
    memset(present,0,sizeof present);
    for(unsigned i=0;i<64;i++)seed(i*16,i*16,i+1);
    for(cut_at=1;cut_at<=64;cut_at++){
        memset(present+4096,0,4096*sizeof *present);
        reset();mount_media();copies=0;
        if(!setjmp(power_cut)){relocate_block(0,0);abort();}
        reset();mount_media();
        for(unsigned j=0;j<64;j++){
            unsigned v=lookup_page(j*16);
            assert(v==(j<cut_at?4096:0)+j*16);
            verify_tag(data[v]+PAGE_BYTES,j*16,v);
        }
    }
    memset(present,0,4096*sizeof *present);
    reset();mount_media();
    for(unsigned j=0;j<64;j++)assert(lookup_page(j*16)==4096+j*16);
    puts("PASS write boundaries, torn header safe stop, 64 GC cuts and post-erase restart");
    memset(present,0,sizeof present);erases=copies=cut_at=0;
}
int main(void){
    setbuf(stdout,NULL);power_cases();
    seed(0,0,1);seed(1,1,9);seed(1,2,8);
    /* Valid old-format header must not be accepted with new rules. */
    Tag old={0x3241454c,0,0,1,0,checksum(data[0],PAGE_BYTES),0};
    old.header_crc=checksum(&old,offsetof(Tag,header_crc));
    memcpy(data[0]+PAGE_BYTES+16,&old,sizeof old);reject(25);
    seed(0,0,1);
    data[0][PAGE_BYTES+16]^=1;reject(25);data[0][PAGE_BYTES+16]^=1;
    seed(1,2,9);reject(27);seed(1,2,8);
    seed(5,32,20);reject(24);present[32]=0;
    for(unsigned v=3;v<1024;v++)seed(v,v,((uint64_t)1<<32)+v);
    reset();mount_media();assert(erases==256);
    assert(lookup_page(0)==0&&lookup_page(1)==1&&lookup_page(2)==UINT32_MAX);
    assert(reverse.virtualSlice[2].logicalSliceAddr==UINT32_MAX);
    for(unsigned i=3;i<1024;i++)assert(lookup_page(i)==i);
    assert(rows.block[0][0][0].permittedProgPage==64);
    assert(blocks.block[2][0].invalidSliceCnt==193);
    assert(resolve_page(5,9)==5&&resolve_page(6,2)==6);
    record_page(data[2]+PAGE_BYTES,4,2);
    Tag t;assert(inspect(&t,data[2]+PAGE_BYTES,data[2],DATA_MAGIC,2));
    assert(generation(&t)==((uint64_t)1<<32)+1024);
    for(int i=0;i<16;i++)assert(data[2][PAGE_BYTES+i]==255);
    printf("PASS mount: 8388608 slots, old-format rejection, header CRC, gaps, ties, overwrite, VSA0, 64-bit resume, +/-4 correction\n");
    relocate_block(0,0);assert(copies==64&&MON.gc==64);
    for(unsigned i=0;i<64;i++){
        assert(lookup_page(i*16)==4096+16*i);
        assert(reverse.virtualSlice[i*16].logicalSliceAddr==UINT32_MAX);
    }
    /* Simulate a power cut after the copies but before victim erase. */
    seed(1,2,8);
    reset();mount_media();
    for(unsigned i=0;i<64;i++)assert(lookup_page(i*16)==4096+16*i);
    printf("PASS 64 GC copies and remount before victim erase\n");
    /* Irregular logical spacing forces approximate predictions. */
    memset(&reverse,255,sizeof reverse);
    lea_init();start_index((lm_store){0});
    extern volatile unsigned corrected_pages;
    unsigned before=corrected_pages;
    for(unsigned i=0;i<120;i++){
        unsigned x=8388352u+(i/4)*8+(i%4);
        seed(x,i,i+1);publish_page(x,i,0);
    }
    lea_flush();
    for(unsigned i=0;i<120;i++)assert(lookup_page(8388352u+(i/4)*8+(i%4))==i);
    assert(corrected_pages>before);
    printf("PASS irregular high-LSA model: %u corrections\n",corrected_pages-before);
    memset(&reverse,255,sizeof reverse);
    lea_init();start_index((lm_store){0});
    publish_page(219939,410300,0);forget_page(410300);
    publish_page(219939,410318,0);assert(lookup_page(219939)==410318);
    lea_flush();assert(lookup_page(219939)==410318);forget_page(410318);
    for(unsigned i=0;i<262144;i++){
        unsigned x=(i*37u)%262144u,v=i+2048;
        reverse.virtualSlice[v].logicalSliceAddr=x;
        lea_put(x,v,0);
    }
    lea_flush();
    for(unsigned i=0;i<262144;i++)assert(lookup_page((i*37u)%262144u)==i+2048);
    assert(!MON.fail&&!MON.wrong);
    printf("PASS 262144 independent lookups\n");
    unsigned randstate=17;
    static unsigned ref[262144];
    for(unsigned i=0;i<262144;i++)ref[(i*37u)%262144u]=i+2048;
    for(unsigned i=0;i<65536;i++){
        randstate=randstate*1664525u+1013904223u;
        unsigned x=randstate>>14;
        assert(lookup_page(x)==ref[x]);
        forget_page(ref[x]);ref[x]=400000+i;publish_page(x,ref[x],i%3==0);
    }
    lea_flush();
    for(unsigned i=0;i<262144;i++)assert(lookup_page(i)==ref[i]);
    close_index();
    printf("PASS 65536 mixed overwrites, 262144 final lookups\n");
    return 0;
}
