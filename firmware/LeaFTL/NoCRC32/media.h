#pragma once
#include <stdint.h>
#include "memory.h"
enum { PAGE_BYTES=16384, SPARE_BYTES=256, FRAMES=32768, META_BLOCKS=256,
       PAGES=256, DATA_MAGIC=0x3341454c, MAP_MAGIC=0x3250414d };
typedef struct {
    uint32_t magic, logical, physical, low, high, map_crc_or_marker, header_crc;
} Tag;
uint32_t checksum(const void*,unsigned);
void seal(void*,const void*,unsigned,unsigned,unsigned,uint64_t);
int inspect_header(Tag*,const void*,unsigned,unsigned);
int inspect(Tag*,const void*,const void*,unsigned,unsigned);
uint64_t generation(const Tag*);
typedef struct {
    unsigned (*physical)(unsigned);
    void (*io)(unsigned slot,int write,void *data,void *spare);
    void (*erase)(unsigned block);
} Backend;
lm_store mapping_store(Backend);
extern volatile uint32_t map_reads,map_writes,map_moves;
