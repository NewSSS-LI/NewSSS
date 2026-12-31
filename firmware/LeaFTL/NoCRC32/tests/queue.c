#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#define USER_DIES 16
static void halt_ftl(unsigned n){(void)n;abort();}
#include "../verify_queue.h"
int main(void){
    CheckQueue q={0};
    for(unsigned i=0;i<65536;i+=16){
        for(unsigned d=0;d<16;d++)assert(check_poll(&q,d,i+d)==WAIT_JOB);
        for(unsigned d=0;d<16;d++){
            assert(check_pick(&q)==d);
            assert(check_poll(&q,d,i+d)==WAIT_JOB);
            check_finish(&q,d,d!=7);
        }
        assert(!q.count&&check_pick(&q)==16);
        for(unsigned d=0;d<16;d++)assert(check_poll(&q,d,i+d)==(d==7?FAIL_JOB:PASS_JOB));
        for(unsigned retry=0;retry<6;retry++){
            assert(check_poll(&q,7,i+7)==WAIT_JOB&&check_pick(&q)==7);
            check_finish(&q,7,retry==5);
            assert(check_poll(&q,7,i+7)==(retry==5?PASS_JOB:FAIL_JOB));
        }
        q.cursor=0;
    }
    puts("PASS 65536 queue entries, 16 ways, injected rejection and requeue");
}
