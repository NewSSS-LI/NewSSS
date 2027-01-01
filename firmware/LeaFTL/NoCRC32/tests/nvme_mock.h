#include <stdint.h>
#include <stdlib.h>
#undef NDEBUG
#include <assert.h>
#include "../persist.h"
#define ASSERT assert
enum {IO_NVM_FLUSH=0,IO_NVM_WRITE=1,IO_NVM_READ=2,IO_NVM_WRITE_ZEROS=8,STORAGE_CAPACITY_H=0};
typedef union {uint32_t dword;struct {unsigned NLB:16;unsigned reserved:16;};}IO_READ_COMMAND_DW12;
typedef union {uint32_t dword[16];struct {unsigned OPC:8;unsigned reserved:24;uint32_t pad[5],PRP1[2],PRP2[2];};} NVME_IO_COMMAND;
typedef struct {unsigned cmdSlotTag;uint32_t cmdDword[16];} NVME_COMMAND;
typedef union {unsigned dword[2];struct {unsigned statusFieldWord,specific;};} NVME_COMPLETION;
extern unsigned storageCapacity_L,manual_write;
void ReqTransNvmeToSlice(unsigned,unsigned,unsigned,unsigned);
void ReqTransSliceToLowLevel(void);
void set_auto_nvme_cpl(unsigned,unsigned,unsigned);
void handle_nvme_io_cmd(NVME_COMMAND*);

#define xil_printf(...) ((void)0)
