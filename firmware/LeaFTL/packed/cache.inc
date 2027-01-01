#include "codec.inc"
static void detach(C*c,unsigned id){
    Directory*d=&c->d;unsigned a=d->prev[id],b=d->next[id];
    if(a==NIL)c->first=b;else d->next[a]=b;
    if(b==NIL)c->last=a;else d->prev[b]=a;
}
static void touch(C*c,unsigned id){
    Directory*d=&c->d;
    if(d->off[id]!=NONE)detach(c,id);
    if(c->last==NIL)c->first=id;else d->next[c->last]=id;
    d->prev[id]=c->last;d->next[id]=NIL;c->last=id;
}
static void normalize(Frame*f,unsigned id){
    for(size_t i=0;i<f->n;i++)for(size_t j=0;j<f->r[i].n;j++){
        Seg*s=f->r[i].v[j];
        if(s[0]&SINGLE)continue;
        if(lo(s)==hi(s)){
            uint32_t p=(uint32_t)prediction(s,256*id+lo(s));
            s[0]=SINGLE|(s[0]&EXACT);memcpy(s+2,&p,4);
        }else if(s[0]&MASK){
            unsigned k=stride(s),regular=1;
            for(unsigned x=lo(s);x<=hi(s);x++)
                if(member(s,x)!=((x-lo(s))%k==0)){regular=0;break;}
            if(regular)s[0]&=~MASK;
        }
    }
}
static void save(C*c,unsigned id,Frame*f){
    normalize(f,id);
    size_t cost;
    uint8_t*b=pack(c,f,&cost);
    uint32_t old=c->d.off[id],len=u16(b);
    if(old==NONE)touch(c,id);
    if(old==NONE || u16(c->pool+old)!=len){
        if(old!=NONE){release(c,old);c->d.off[id]=NONE;}
        c->d.off[id]=reserve(c,len);
    }
    memcpy(c->pool+c->d.off[id],b,len);
    c->used-=c->d.cost[id];c->used+=len;c->d.cost[id]=len;
}
static void fetch(C*c,unsigned id,Frame*f){
    uint32_t key=c->d.gtd[id];
    uint8_t header[2];
    if(!c->io.read||c->io.read(c->io.ctx,key,header,2))fail(c);
    unsigned n=u16(header);if(n<8)fail(c);
    uint8_t*b=take(c,n);
    if(c->io.read(c->io.ctx,key,b,n)||u16(b)!=n)fail(c);
    scan(c,b,f,NULL);c->stat.reads++;
}
static void flush(C*c){
    while(c->used>c->limit){
        unsigned id=c->first;
        if(id>=COUNT||!c->io.write)fail(c);
        const uint8_t*b=c->pool+c->d.off[id];
        /* Immutable backing survives a read-only eviction. */
        if(get(c->d.dirty,id)||c->d.gtd[id]==NONE){
            uint32_t key=id;
            if(c->io.write(c->io.ctx,b,u16(b),&key)||key==NONE)fail(c);
            c->d.gtd[id]=key;c->stat.writes++;
            c->stat.dirty_writes++;
        }
        c->d.dirty[id/8]&=~(1u<<(id%8));
        detach(c,id);release(c,c->d.off[id]);c->d.off[id]=NONE;
        c->used-=c->d.cost[id];c->d.cost[id]=0;
        reset(c);
    }
}
C*lm_create(size_t budget,double gamma,lm_store store){
    if(!(gamma>0)||!isfinite(gamma))return NULL;
    C*c=calloc(1,sizeof *c);if(!c)return NULL;
    memset(c->d.off,255,sizeof c->d.off);memset(c->d.gtd,255,sizeof c->d.gtd);
    c->first=c->last=NIL;c->limit=budget;
    c->gamma=gamma;c->io=store;peak(c);return c;
}
void lm_close(C*c){
    if(c){reset(c);free(c->pool);free(c);}
}
int lm_update(C*c,const lm_pair*p,size_t n){
    if(!c||c->failed||!n||n>256||!p)return -1;
    if(setjmp(c->abort_op))return -1;
    for(size_t i=0;i<n;i++)
        if(p[i].lpa/256>=COUNT||(i&&(p[i].lpa<=p[i-1].lpa||!p[i].ppa||p[i].ppa!=p[i-1].ppa+1)))fail(c);
    for(size_t i=0,j;i<n;i=j){
        unsigned id=p[i].lpa/256;
        for(j=i+1;j<n&&p[j].lpa/256==id;j++);
        Frame f={0};unpack(c,id,&f);
        if(c->d.off[id]!=NONE)touch(c,id);
        else if(c->d.gtd[id]!=NONE)fetch(c,id,&f);
        c->d.gtd[id]=NONE;
        update_frame(c,&f,p+i,j-i);save(c,id,&f);
        put(c->d.dirty,id);reset(c);
    }
    flush(c);return 0;
}
int lm_lookup(C*c,uint32_t x,lm_result*out){
    if(!c||c->failed||!out||x/256>=COUNT)return -1;
    if(setjmp(c->abort_op))return -1;
    unsigned id=x/256;
    Frame f={0};*out=(lm_result){0};
    if(c->d.off[id]!=NONE){
        touch(c,id);unpack(c,id,&f);size_t before=f.n;
        *out=search(c,&f,x);
        if(before!=f.n)save(c,id,&f);
    }
    if(out->found)c->stat.hits++;
    else{
        c->stat.misses++;
        if(c->d.off[id]!=NONE||c->d.gtd[id]==NONE){reset(c);return 1;}
        Frame older={0};fetch(c,id,&older);*out=search(c,&older,x);
        for(size_t j=0;j<older.n;j++)add_run(c,&f,f.n,older.r[j]);
        save(c,id,&f);
    }
    reset(c);flush(c);return out->found?0:1;
}
int lm_compact(C*c,int lift){
    if(!c||c->failed)return -1;
    if(setjmp(c->abort_op))return -1;
    for(unsigned id=c->first;id!=NIL;id=c->d.next[id]){
        Frame f={0};unpack(c,id,&f);compact_frame(c,&f);
        if(lift)promote(c,&f);
        save(c,id,&f);reset(c);
    }
    return 0;
}
int lm_stats_read(C*c,lm_stats*out){
    if(!c||c->failed||!out)return -1;
    if(setjmp(c->abort_op))return -1;
    *out=c->stat;out->model=c->used;
    out->directory=sizeof(Directory);out->context=sizeof *c-sizeof(Directory);
    out->requested=sizeof *c+c->cap;out->spare=c->cap-c->end;
    size_t measured=0;
    for(unsigned id=c->first;id!=NIL;id=c->d.next[id]){
        if(id>=COUNT||++out->resident_frames>COUNT||c->d.off[id]>=c->end)fail(c);
        scan(c,c->pool+c->d.off[id],NULL,out);
        measured+=c->d.cost[id];
    }
    out->holes=c->holes;
    if(measured!=c->used||out->holes+out->runs+out->payload+out->flags+out->bitmap!=c->end)fail(c);
    return 0;
}
