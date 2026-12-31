#pragma once
#include <stdint.h>
/* learnedftl.py: FlashMetadata.update passes a clipped 35-entry slice.
   OutOfBandAreasMemOpt instead looks up the current LPN with radius 2*gamma. */
enum { OOB_GAMMA=4, OOB_RADIUS=2*OOB_GAMMA, OOB_CONTEXT=17,
       OOB_COUNT=35, OOB_FIFO=16 };
typedef struct {uint32_t source[OOB_FIFO],count,next;} OobHistory;
static inline int covered(uint32_t source,uint32_t actual){
    return (source>actual?source-actual:actual-source)<=OOB_RADIUS;
}
static inline int history_hit(const OobHistory*h,uint32_t actual){
    for(unsigned i=0;i<h->count;i++)if(covered(h->source[i],actual))return 1;
    return 0;
}
static inline void remember_source(OobHistory*h,uint32_t source){
    h->source[h->next]=source;h->next=(h->next+1)%OOB_FIFO;
    if(h->count<OOB_FIFO)h->count++;
}
static inline int64_t adjacent_source(uint32_t predicted){
    return (int64_t)(predicted/256)*256+(predicted%256<128?-1:256);
}
