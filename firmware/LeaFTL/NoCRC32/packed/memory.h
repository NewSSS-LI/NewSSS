#ifndef LEA_MEMORY_H
#define LEA_MEMORY_H
#include <stdint.h>
#include <stddef.h>
typedef struct lm_cache lm_cache;
typedef struct {uint32_t lpa, ppa;} lm_pair;
typedef struct {
    size_t model, payload, bitmap, flags, runs, directory, context, holes, spare, scratch_peak;
    size_t resident_frames, segments, singletons, bitmaps, peak_request, requested;
    uint64_t reads, writes, dirty_writes, hits, misses, promotions, compactions;
} lm_stats;
typedef struct {int found, exact; int64_t ppa; size_t probes;} lm_result;
/* Pairs are from a single sorted physical block allocation, max 256.
   A failed operation poisons the cache. Close it before retrying. */
typedef struct {
    void *ctx;
    int (*write)(void *, const uint8_t *, uint16_t, uint32_t *);
    int (*read)(void *,uint32_t,uint8_t *,uint16_t);
} lm_store;
lm_cache *lm_create(size_t budget,double gamma,lm_store store);
int lm_update(lm_cache*,const lm_pair*,size_t);
int lm_lookup(lm_cache*,uint32_t,lm_result*);
int lm_compact(lm_cache*,int promote);
int lm_stats_read(lm_cache*,lm_stats*);
void lm_close(lm_cache*);
#endif
