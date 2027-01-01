#include "guard.h"
size_t active_bytes,guard_count,high_water;
__attribute__((destructor)) static void finish(void){
    printf("GUARD allocations=%zu peak=%zu outstanding=%zu\n",guard_count,high_water,active_bytes);
    if(active_bytes)abort();
}
