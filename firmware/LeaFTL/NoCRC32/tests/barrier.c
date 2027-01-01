#include "nvme_mock.h"
#include "../lea.h"
#include <stdio.h>
#include <setjmp.h>
#include <string.h>
volatile LeaMonitor MON;
unsigned storageCapacity_L=4096,manual_write;
enum {AVAILABLE_DATA_BUFFER_ENTRY_COUNT=256, DATA_BUF_DIRTY=1};
static struct {struct {unsigned dirty,logicalSliceAddr,prevEntry;}dataBuf[256];} cache,*dataBufMapPtr=&cache;
static unsigned pending,req,queued,complete,code,stable,scheduled,fail_at,flushes,last;
static jmp_buf cut;
_Noreturn void halt_ftl(unsigned err){assert(err==4);longjmp(cut,1);}
static void persist_entry(unsigned i){
    assert(!pending&&cache.dataBuf[i].dirty);
    if(scheduled)assert(last<cache.dataBuf[i].logicalSliceAddr);
    last=cache.dataBuf[i].logicalSliceAddr;
    scheduled++;cache.dataBuf[i].dirty=0;
}
static void SyncAllLowLevelReqDone(void){
    if(scheduled&&fail_at==1)longjmp(cut,1);
    pending=0;stable+=scheduled;scheduled=0;
}
void lea_flush(void){flushes++;if(fail_at==2&&stable>258)MON.fail=4;}
enum {DATA_BUF_NONE=65535};
static struct {unsigned tailEntry;} dataBufLruList;
#include "../drain.inc"
void set_auto_nvme_cpl(unsigned tag,unsigned unused,unsigned status){
    assert(tag==7&&!manual_write);
    if(!status)assert(!pending&&!scheduled&&!queued);
    complete++;code=status;
}
void ReqTransNvmeToSlice(unsigned tag,unsigned lba,unsigned nlb,unsigned op){
    assert(tag==7&&op==1);req=lba;queued=nlb+1;
}
void ReqTransSliceToLowLevel(void){
    if(!queued)return;
    pending=1;cache.dataBuf[0].dirty=1;cache.dataBuf[0].logicalSliceAddr=req;
    if(!manual_write)complete++;
    queued=0;
}
static void cmd(unsigned op,unsigned lba,unsigned nlb,int fua){
    NVME_COMMAND c={.cmdSlotTag=7};c.cmdDword[0]=op;c.cmdDword[10]=lba;c.cmdDword[12]=nlb|(fua?1u<<30:0);
    handle_nvme_io_cmd(&c);ReqTransSliceToLowLevel();
}
int main(void){
    setbuf(stdout,NULL);
    for(unsigned j=0;j<256;j++){
        cache.dataBuf[j].dirty=1;cache.dataBuf[j].logicalSliceAddr=255-j;
        cache.dataBuf[j].prevEntry=j+1;
    }
    pending=1;drain_group(255);
    assert(writeback_active && !stable && scheduled==16);
    finish_writeback();assert(!writeback_active);
    assert(!flushes && stable==16 && !cache.dataBuf[255].dirty);
    for(unsigned j=0;j<255;j++)assert(cache.dataBuf[j].dirty==(j>=15));
    drain_dirty();assert(stable==256&&flushes==1);
    stable=flushes=0;
    puts("PASS bounded LRU writeback and full residual flush");
    cmd(1,1,0,0);assert(complete==1&&!stable&&pending);
    cmd(0,0,0,0);assert(complete==2&&stable==1&&flushes==1);
    for(unsigned j=0;j<256;j++){cache.dataBuf[j].dirty=1;cache.dataBuf[j].logicalSliceAddr=255-j;}
    cmd(1,4095,0,1);assert(complete==3&&stable==258&&flushes==3&&!code);
    for(fail_at=1;fail_at<=2;fail_at++){
        if(!setjmp(cut)){cmd(1,2,0,1);abort();}
        assert(complete==3);manual_write=pending=queued=scheduled=MON.fail=0;
        memset(&cache,0,sizeof cache);
    }
    fail_at=0;
    puts("PASS flush, FUA, dirty sort, DMA/program barriers and failed-completion suppression");
    cmd(1,4095,1,1);assert(complete==4&&code==0x100&&!pending&&stable==259);
    cmd(2,4096,0,0);assert(complete==5&&code==0x100);
    cmd(8,0,0,0);assert(complete==6&&code==2);
    cmd(1,0,256,0);assert(complete==7&&code==4&&!pending);
    puts("PASS range and unsupported commands");
}
