/* AllocateDataBuf already moved the victim to the head. Start with it,
   then walk from the new tail. A durability barrier visits every slot. */
/* One eviction group in flight. Buffer dependencies serialize reuse.
   Fence before a read miss (including RMW), a new plan or a barrier. */
static unsigned writeback_active;
static void finish_writeback(void){
    if(!writeback_active)return;
    SyncAllLowLevelReqDone();
#ifdef BOARD
    clear_plan();
#endif
    writeback_active=0;
    if(MON.fail)halt_ftl(MON.fail);
}
static void drain_group(unsigned victim){
    const int full=victim==DATA_BUF_NONE;
    unsigned order[AVAILABLE_DATA_BUFFER_ENTRY_COUNT],n=0;
    if(writeback_active)finish_writeback();else SyncAllLowLevelReqDone();
    unsigned cursor=dataBufLruList.tailEntry;
    for(unsigned k=0;k<AVAILABLE_DATA_BUFFER_ENTRY_COUNT;k++){
        unsigned i=k;
        if(!full){
            if(n==16)break;
            i=k?cursor:victim;
            if(i==DATA_BUF_NONE || (k && i==victim))break;
            if(k)cursor=dataBufMapPtr->dataBuf[i].prevEntry;
        }
        if(dataBufMapPtr->dataBuf[i].dirty!=DATA_BUF_DIRTY)continue;
        unsigned j=n++;
        while(j && dataBufMapPtr->dataBuf[order[j-1]].logicalSliceAddr >
                   dataBufMapPtr->dataBuf[i].logicalSliceAddr){
            order[j]=order[j-1];j--;
        }
        order[j]=i;
    }
#ifdef BOARD
    plan_neighbors(order,n);
#endif
    for(unsigned i=0;i<n;i++)persist_entry(order[i]);
    writeback_active=1;
    if(!full)return;
    finish_writeback();
    lea_flush();
    if(MON.fail)halt_ftl(MON.fail);
}
void drain_dirty(void){drain_group(DATA_BUF_NONE);}
