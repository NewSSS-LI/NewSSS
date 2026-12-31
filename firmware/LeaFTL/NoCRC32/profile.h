#pragma once
#ifdef BOARD
#include "xparameters.h"
/* Non-invasive: never reconfigure a BSP-owned timer. Snapshots expose enable.
   Elapsed ticks are modulo 2^32 per interval. Categories may nest. */
enum {VERIFY_TIME, SEAL_TIME, LOOKUP_TIME, NAND_POLL_TIME, DMA_POLL_TIME, N_TIMES};
extern unsigned long long ticks[N_TIMES];
static inline unsigned tick(void){
    return *(volatile unsigned*)XPAR_GLOBAL_TIMER_BASEADDR;
}
#define MEASURE(id,statement) do {unsigned begin_tick=tick(); statement; ticks[id]+=(unsigned)(tick()-begin_tick);}while(0)
#else
#define MEASURE(id,statement) do {statement;}while(0)
#endif
