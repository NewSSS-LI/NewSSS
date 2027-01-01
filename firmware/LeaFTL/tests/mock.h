#pragma once
#include <stdint.h>
#include <stdlib.h>
enum {USER_DIES=16,USER_BLOCKS_PER_DIE=2048,RESERVED_FREE_BLOCK_COUNT=1,
      REQ_CODE_READ=8,REQ_CODE_WRITE=0,REQ_CODE_ERASE=12,
      BYTES_PER_SPARE_REGION_OF_NAND_ROW=1872,BLOCK_NONE=65535};
#define LSA_NONE UINT32_MAX
#define Vsa2VblockTranslation(y) ((y)/4096)
#define Vorg2VsaTranslation(d,b,i) ((d)+16*((b)*256+(i)))
#define Vdie2PchTranslation(d) ((d)%8)
#define Vdie2PwayTranslation(d) ((d)/8)
typedef struct {unsigned bad,free,currentPage,invalidSliceCnt,prevBlock,nextBlock;} Entry,*P_VIRTUAL_BLOCK_ENTRY;
extern struct Reverse {struct {unsigned logicalSliceAddr;}virtualSlice[1<<23];} *virtualSliceMapPtr;
extern struct Blocks {Entry block[16][2048];} *virtualBlockMapPtr;
extern struct Dies {struct {unsigned freeBlockCnt;}die[16];} *virtualDieMapPtr;
extern struct Rows {struct {unsigned permittedProgPage;}block[8][2][2048];} *rowAddrDependencyTablePtr;
void mock_transfer(unsigned,unsigned,int,uint8_t*);
int mock_blank(unsigned);
_Noreturn void mock_halt(unsigned);
void PutToFbList(unsigned,unsigned);
void PutToGcVictimList(unsigned,unsigned,unsigned);
static inline void SyncAllLowLevelReqDone(void){}
