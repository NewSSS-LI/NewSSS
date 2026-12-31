#include <stdio.h>
#include <assert.h>
#include <setjmp.h>
#include "../profile.h"
enum {USER_CHANNELS=8,USER_DIES=16,REQ_STATUS_DONE=1,REQ_STATUS_RUNNING=0,
REQ_STATUS_FAIL=2,REQ_CODE_READ_TRANSFER=8,REQ_OPT_NAND_ADDR_VSA=0,
REQ_OPT_DATA_BUF_TEMP_ENTRY=1,REQ_OPT_NAND_ECC_ON=1};
static struct {unsigned headReq;} nandReqQ[8][2];
static struct {int retryLimit[8][2];} retries,*retryLimitTablePtr=&retries;
typedef struct {
    unsigned reqCode,logicalSliceAddr;
    struct {unsigned nandAddr,dataBufFormat,nandEcc;}reqOpt;
    struct {unsigned virtualSliceAddr;}nandInfo;
} Req,*P_SSD_REQ_FORMAT;
static struct {Req reqPool[128];} requests,*reqPoolPtr=&requests;
static unsigned char data[128],spare[128];
static void *GenerateSpareDataBufAddr(unsigned i){return spare+i;}
static void *GenerateDataBufAddr(unsigned i){return data+i;}
static int check_data_tag(void *s,unsigned x,unsigned y){
    assert(x<128&&s==spare+x&&y==x+1);
    return data[x]==0;
}
static jmp_buf stop;
static unsigned fail_code;
static _Noreturn void halt_ftl(unsigned n){fail_code=n;longjmp(stop,1);}
#include "../verify_dispatch.inc"
int main(void){
    for(unsigned base=0;base<128;base+=16){
        for(unsigned d=0;d<16;d++){
            unsigned i=base+d,c=d%8,w=d/8;
            nandReqQ[c][w].headReq=i;
            requests.reqPool[i]=(Req){8,i,{0,d%2,1},{i+1}};
            retries.retryLimit[c][w]=5;
            assert(checked_status(c,w,1)==0);
        }
        for(unsigned d=0;d<16;d++){
            verify_one();
            assert(checked_status(d%8,d/8,1)==1);
        }
    }
    data[112]=1;
    for(int n=5;n>=1;n--){
        retries.retryLimit[0][0]=n;
        assert(!checked_status(0,0,1));verify_one();
        assert(checked_status(0,0,1)==REQ_STATUS_FAIL);
    }
    data[112]=0;
    assert(!checked_status(0,0,1));verify_one();assert(checked_status(0,0,1)==1);
    data[112]=1;retries.retryLimit[0][0]=0;
    assert(!checked_status(0,0,1));verify_one();
    if(!setjmp(stop)){checked_status(0,0,1);assert(0);}
    assert(fail_code==21);
    assert(!checked_status(0,0,1));nandReqQ[0][0].headReq++;
    if(!setjmp(stop)){verify_one();assert(0);}
    assert(fail_code==43);
    puts("PASS 128 slice dispatch, normal/GC, transient and permanent faults, wrong slot");
}
