#include "../media.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static unsigned seed=123;
static unsigned rnd(void){seed=1664525u*seed+1013904223u;return seed;}
static void check_tags(void){
    uint8_t p[PAGE_BYTES],s[SPARE_BYTES]; Tag t;
    for(unsigned i=0;i<sizeof p;i++)p[i]=rnd()>>24;
    seal(s,p,DATA_MAGIC,8388607,0,UINT64_MAX);
    assert(inspect(&t,s,p,DATA_MAGIC,0)&&generation(&t)==UINT64_MAX);
    assert(!inspect(&t,s,p,MAP_MAGIC,0)&&!inspect(&t,s,p,DATA_MAGIC,1));
    for(unsigned i=0;i<sizeof(Tag)*8;i++){
        s[16+i/8]^=1u<<(i%8);assert(!inspect(&t,s,p,DATA_MAGIC,0));
        s[16+i/8]^=1u<<(i%8);
    }
    seal(s,NULL,DATA_MAGIC,23,0,1);
    assert(inspect(&t,s,NULL,DATA_MAGIC,0));
    p[0]^=1;assert(inspect(&t,s,p,DATA_MAGIC,0));
    t.map_crc_or_marker^=1;
    t.header_crc=checksum(&t,offsetof(Tag,header_crc));
    memcpy(s+16,&t,sizeof t);
    assert(!inspect(&t,s,p,DATA_MAGIC,0));
    seal(s,p,MAP_MAGIC,23,0,1);
    for(unsigned i=0;i<PAGE_BYTES;i+=16){
        p[i]^=1;assert(!inspect(&t,s,p,MAP_MAGIC,0));p[i]^=1;
    }
    seal(s,p,DATA_MAGIC,0,0,0);assert(!inspect(&t,s,p,DATA_MAGIC,0));
    puts("PASS 224 tag bit flips, no payload access, 1024 map faults, wrong type/address, zero generation");
}
static void mixed(unsigned base){
    lm_cache*c=lm_create(1<<20,4,(lm_store){0});assert(c);
    unsigned truth[256]={0};lm_pair pairs[256];unsigned maxerr=0;
    for(unsigned k=0;k<2000;k++){
        unsigned n=0,y=(k%2?8388352:8)+(rnd()%7);
        for(unsigned i=0;i<256;i++)if((rnd()>>24)<(k%5==0?128:15)){
            truth[i]=y+n;pairs[n]=(lm_pair){base+i,y+n};n++;
        }
        if(n)assert(!lm_update(c,pairs,n));
        if(k%13==0)assert(!lm_compact(c,1));
        for(unsigned i=0;i<256;i++){
            lm_result r;int rc=lm_lookup(c,base+i,&r);
            if(!truth[i]){assert(rc==1);continue;}
            assert(rc==0);
            long long d=llabs(r.ppa-truth[i]);
            if(d>4|| (r.exact&&d)){fprintf(stderr,"round %u x %u error %lld\n",k,base+i,d);abort();}
            if(d>maxerr)maxerr=d;
        }
    }
    printf("PASS frame base %u, 512000 checks, max error %u\n",base,maxerr);
    lm_close(c);
}
int main(void){setbuf(stdout,NULL);check_tags();mixed(0);mixed(8388352);}
