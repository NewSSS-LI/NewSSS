#include "../memory.h"
#include <stdio.h>
#include <stdlib.h>
#undef NDEBUG
#include <assert.h>
int main(void){
    double g;unsigned n,start;
    while(scanf("%lf %u %u",&g,&n,&start)==3){
        assert(n>0&&n<=256);lm_pair p[256];lm_result r;
        lm_cache*c=lm_create(65536,g,(lm_store){0});assert(c);
        for(unsigned i=0;i<n;i++){
            assert(scanf("%u",&p[i].lpa)==1);p[i].ppa=start+i;
        }
        assert(!lm_update(c,p,n));
        lm_stats s;assert(!lm_stats_read(c,&s));
        printf("%zu %zu %zu",s.segments,s.model,s.bitmap);
        for(unsigned i=0;i<n;i++){
            assert(!lm_lookup(c,p[i].lpa,&r));
            assert(llabs(r.ppa-p[i].ppa)<=4 && (!r.exact||r.ppa==p[i].ppa));
            printf(" %lld",(long long)r.ppa);
        }
        puts("");lm_close(c);
    }
    return 0;
}
