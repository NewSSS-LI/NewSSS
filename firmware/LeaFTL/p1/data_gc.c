#include "../tests/mock.h"
#include "../persist.h"
#include "../lea.h"
#include <string.h>
#include <stdio.h>
#undef NDEBUG
#include <assert.h>
volatile LeaMonitor MON;
struct Reverse reverse,*virtualSliceMapPtr=&reverse;
struct Blocks blocks,*virtualBlockMapPtr=&blocks;
struct Dies dies,*virtualDieMapPtr=&dies;
struct Rows rows,*rowAddrDependencyTablePtr=&rows;
enum {D=16,B=10,L=32768,OPS=65536};
static struct {unsigned version;uint8_t spare[256];} nand[D*B*256];
static unsigned cur[D],reserve[D],expected[L],where[L],programs,reads,erases,extra,seed;
static uint8_t payload[PAGE_BYTES];
static unsigned rnd(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
_Noreturn void mock_halt(unsigned code){fprintf(stderr,"halt %u programs %u\n",code,programs);abort();}
int mock_blank(unsigned v){return !nand[v].version;}
void PutToFbList(unsigned d,unsigned b){abort();}
void PutToGcVictimList(unsigned d,unsigned b,unsigned n){abort();}
static void fill(uint8_t *buf,unsigned x,unsigned version){
    memset(buf,version,PAGE_BYTES);memcpy(buf,&x,4);memcpy(buf+4,&version,4);
}
static void read_data(unsigned v,unsigned x,uint8_t*buf){
    assert(v<D*B*256&&x<L&&where[x]==v&&nand[v].version==expected[x]);
    fill(buf,x,nand[v].version);reads++;
}
void mock_transfer(unsigned v,unsigned op,int raw,uint8_t*p){
    assert(op==REQ_CODE_READ&&!raw&&v<D*B*256);
    unsigned x=reverse.virtualSlice[v].logicalSliceAddr;
    read_data(v,x,p);memcpy(p+PAGE_BYTES,nand[v].spare,256);extra++;
}
static unsigned program(unsigned d,unsigned x){
    Entry*e=&blocks.block[d][cur[d]];
    assert(e->currentPage<256);
    unsigned v=Vorg2VsaTranslation(d,cur[d],e->currentPage++);
    assert(!nand[v].version);
    nand[v].version=expected[x];where[x]=v;
    record_page(nand[v].spare,x,v);programs++;return v;
}
unsigned queue_copy(unsigned d,unsigned b,unsigned x,unsigned v){
    assert(b!=cur[d]);read_data(v,x,payload);
    verify_tag(nand[v].spare,x,v);
    return program(d,x);
}
static void ensure(unsigned d){
    if(blocks.block[d][cur[d]].currentPage<256)return;
    for(unsigned b=0;b<B;b++)if(b!=reserve[d]&&!blocks.block[d][b].currentPage){cur[d]=b;return;}
    assert(blocks.block[d][reserve[d]].currentPage==0);
    unsigned victim=0,max=0;
    for(unsigned b=0;b<B;b++)if(blocks.block[d][b].invalidSliceCnt>max){
        max=blocks.block[d][b].invalidSliceCnt;victim=b;
    }
    assert(max&&victim!=reserve[d]);
    cur[d]=reserve[d];relocate_block(d,victim);
    for(unsigned i=0;i<256;i++){
        unsigned v=Vorg2VsaTranslation(d,victim,i);
        assert(reverse.virtualSlice[v].logicalSliceAddr==UINT32_MAX);nand[v].version=0;
    }
    blocks.block[d][victim]=(Entry){0};erases++;reserve[d]=victim;
}
static void write_page(unsigned x,unsigned d){
    ensure(d);
    if(expected[x]){
        unsigned old=lookup_page(x);assert(old==where[x]);
        blocks.block[old%16][old/4096].invalidSliceCnt++;forget_page(old);
    }
    expected[x]++;fill(payload,x,expected[x]);unsigned v=program(d,x);
    publish_page(x,v,0);
}
static void check(unsigned x){
    unsigned v=lookup_page(x);read_data(v,x,payload);verify_tag(nand[v].spare,x,v);
}
static int cmp(const void*a,const void*b){return *(const int*)a-*(const int*)b;}
static void run(int random){
    seed=0x19b34a2;memset(&reverse,255,sizeof reverse);memset(&blocks,0,sizeof blocks);
    memset(nand,0,sizeof nand);memset(cur,0,sizeof cur);memset(expected,0,sizeof expected);
    for(unsigned i=0;i<D;i++)reserve[i]=B-1;
    lea_init();start_index((lm_store){0});
    for(unsigned i=0;i<L;i++)write_page(i,i%16);
    lea_flush();programs=reads=erases=extra=0;
    for(unsigned i=0;i<OPS;i+=256){
        int ids[256];
        for(unsigned j=0;j<256;j++)ids[j]=random?rnd()%L:(i+j)%L;
        qsort(ids,256,sizeof(int),cmp);
        for(unsigned j=0;j<256;j++)write_page(ids[j],j%16);
        lea_flush();
        for(unsigned j=0;j<256;j++)check(random?rnd()%L:(i+j)%L);
    }
    assert(programs==OPS+MON.gc&&reads==OPS+MON.gc+extra&&erases&&!MON.fail&&!MON.wrong);
    unsigned w=programs,r=reads,o=extra;
    for(unsigned x=0;x<L;x++)check(x);
    printf("%s,%u,%u,%u,%u,%u,%u,%.6f,%.6f\n",random?"random":"sequential",OPS,w,r,MON.gc,o,erases,(double)w/OPS,(double)r/OPS);
    close_index();
}
int main(void){setbuf(stdout,NULL);puts("trace,ops_each,programs,reads,gc_moves,extra_reads,erases,WAF,RAF");run(0);run(1);}
