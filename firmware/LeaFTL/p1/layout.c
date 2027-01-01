/* ARM ABI size probe, never linked to the board image. */
#include "../memory_map.h"
#include "../packed/memory.c"
char abi_cache[sizeof(C)];
char abi_directory[sizeof(Directory)];
char abi_context[sizeof(C)-sizeof(Directory)];
char abi_scratch_header[sizeof(Page)];
char abi_reverse[sizeof(VIRTUAL_SLICE_MAP)];
char abi_management[FTL_MANAGEMENT_END_ADDR+1-DATA_BUFFER_MAP_ADDR];
char abi_buffers[RESERVED_DATA_BUFFER_BASE_ADDR-DATA_BUFFER_BASE_ADDR];
char abi_completion[TEMPORARY_PAY_LOAD_ADDR-COMPLETE_FLAG_TABLE_ADDR];
char abi_scan[(sizeof(uint64_t)+sizeof(unsigned))*SLICES_PER_SSD];
