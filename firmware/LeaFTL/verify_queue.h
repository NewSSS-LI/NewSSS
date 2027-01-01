#pragma once
/* Single scheduler owner. A way stays on its report list with buffer and
   request pinned until the verifier hands back that exact slot. */
typedef struct {unsigned state,slot;} CheckJob;
typedef struct {CheckJob job[USER_DIES];unsigned cursor,count;} CheckQueue;
enum {EMPTY_JOB,WAIT_JOB,PASS_JOB,FAIL_JOB};
static inline unsigned check_pick(CheckQueue *q){
    if(q->count)for(unsigned i=0;i<USER_DIES;i++){
        unsigned d=q->cursor;
        q->cursor=(d+1)%USER_DIES;
        if(q->job[d].state==WAIT_JOB)return d;
    }
    return USER_DIES;
}
static inline unsigned check_poll(CheckQueue *q,unsigned d,unsigned slot){
    CheckJob *j=&q->job[d];
    if(!j->state){
        j->slot=slot;j->state=WAIT_JOB;q->count++;
    }
    if(j->slot!=slot)halt_ftl(43);
    unsigned state=j->state;
    if(state!=WAIT_JOB)j->state=EMPTY_JOB;
    return state;
}
static inline void check_finish(CheckQueue *q,unsigned d,int ok){
    if(q->job[d].state!=WAIT_JOB||!q->count)halt_ftl(43);
    q->job[d].state=ok?PASS_JOB:FAIL_JOB;q->count--;
}
