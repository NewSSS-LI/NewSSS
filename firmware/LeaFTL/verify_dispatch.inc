#include "verify_queue.h"
static CheckQueue checks;
static unsigned checked_status(unsigned ch,unsigned way,unsigned status){
    unsigned slot=nandReqQ[ch][way].headReq;
    P_SSD_REQ_FORMAT r=&reqPoolPtr->reqPool[slot];
    if(status!=REQ_STATUS_DONE || r->reqCode!=REQ_CODE_READ_TRANSFER ||
       r->reqOpt.nandAddr!=REQ_OPT_NAND_ADDR_VSA ||
       r->reqOpt.dataBufFormat>REQ_OPT_DATA_BUF_TEMP_ENTRY ||
       r->reqOpt.nandEcc!=REQ_OPT_NAND_ECC_ON)return status;
    unsigned j=check_poll(&checks,way*USER_CHANNELS+ch,slot);
    if(j==FAIL_JOB && retryLimitTablePtr->retryLimit[ch][way]<=0)halt_ftl(21);
    return j==WAIT_JOB?REQ_STATUS_RUNNING:j==PASS_JOB?REQ_STATUS_DONE:REQ_STATUS_FAIL;
}
static void verify_one(void){
    unsigned d=check_pick(&checks);
    if(d==USER_DIES)return;
    unsigned slot=checks.job[d].slot;
    if(nandReqQ[d%USER_CHANNELS][d/USER_CHANNELS].headReq!=slot)halt_ftl(43);
    P_SSD_REQ_FORMAT r=&reqPoolPtr->reqPool[slot];
#ifdef BOARD
    asm volatile("dmb sy" ::: "memory");
#endif
    int ok;
    MEASURE(VERIFY_TIME,ok=check_data_tag((void*)GenerateSpareDataBufAddr(slot),
                         r->logicalSliceAddr,r->nandInfo.virtualSliceAddr));
    check_finish(&checks,d,ok);
}
