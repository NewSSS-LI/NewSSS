#pragma once
#include <stdint.h>
#define LSAS (1u<<23)
typedef struct {
    uint32_t magic,stage,ids,gate;
    uint32_t updates,gc,batches,groups;
    uint32_t reads,pending,matched,wrong;
    uint32_t miss,fail,used,live;
} LeaMonitor;
#ifdef BOARD
#define BOOT_MON (*(volatile LeaMonitor*)0x00f00000u)
extern volatile LeaMonitor *active_mon;
#define MON (*active_mon)
void isolate_runtime_stats(void);
#else
extern volatile LeaMonitor MON;
#endif
void lea_init(void);
void close_index(void);
void lea_put(uint32_t,uint32_t,int);
void lea_flush(void);
