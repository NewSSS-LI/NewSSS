/* Port of Segment.merge, LogPLR.add_segments and LogPLR.promote. */
static int overlap(const Seg*a,const Seg*b){return lo(a)<=hi(b)&&lo(b)<=hi(a);}
static size_t lower(const Run*r,unsigned x){
    size_t i=0,j=r->n;
    while(i<j){
        size_t m=(i+j)/2;
        if(lo(r->v[m])<x)i=m+1;else j=m;
    }
    return i;
}
static size_t candidate(const Run*r,unsigned x){
    size_t i=lower(r,x);
    return i && (i==r->n || lo(r->v[i])!=x)?i-1:i;
}
static void insert(C*c,Run*r,size_t i,Seg*s){
    if(r->n==r->cap){
        r->cap=r->n?r->n*2:1;
        r->v=grow(c,r->v,r->n*sizeof(Seg*),r->cap*sizeof(Seg*));
    }
    memmove(r->v+i+1,r->v+i,(r->n-i)*sizeof(Seg*));r->v[i]=s;r->n++;
}
static Seg *remove_at(C*c,Run*r,size_t i){ (void)c;
    Seg*s=r->v[i];r->n--;
    memmove(r->v+i,r->v+i+1,(r->n-i)*sizeof(Seg*));
    return s;
}
static void add_run(C*c,Frame*f,size_t i,Run r){
    if(f->n==f->cap){
        f->cap=f->n?f->n*2:1;
        f->r=grow(c,f->r,f->n*sizeof(Run),f->cap*sizeof(Run));
    }
    memmove(f->r+i+1,f->r+i,(f->n-i)*sizeof(Run));f->r[i]=r;f->n++;
}
static void prune(C*c,Frame*f){ (void)c;
    size_t n=0;
    for(size_t i=0;i<f->n;i++)if(f->r[i].n)f->r[n++]=f->r[i];
    f->n=n;
}
static void promote(C*c,Frame*f){
    if(f->n<=10)return;
    for(size_t i=1;i<f->n;i++){
        Run*r=f->r+i;
        for(size_t j=r->n;j-- >0;){
            Seg*s=r->v[j];size_t level=i;
            while(level){
                Run*u=f->r+level-1;
                size_t k=lower(u,lo(s));
                if((k&&overlap(u->v[k-1],s))||(k<u->n&&overlap(u->v[k],s)))break;
                level--;
            }
            if(level<i){
                Run*u=f->r+level;
                insert(c,u,lower(u,lo(s)),remove_at(c,r,j));c->stat.promotions++;
            }
        }
    }
    prune(c,f);
}
/* Keep each offset in one level only. Trimming the endpoints of a
   regular model cannot represent an overwrite in the middle. Materialize
   a mask for that case before promotion can expose a stale prediction. */
static void update_frame(C*c,Frame*f,const lm_pair*p,size_t n){
    uint8_t replaced[32]={0};
    for(size_t j=0;j<n;j++)put(replaced,p[j].lpa%256);
    for(size_t level=0;level<f->n;level++){
        Run*r=f->r+level;
        size_t keep=0;
        for(size_t j=0;j<r->n;j++){
            Seg*s=r->v[j];
            unsigned first=256,last=0,changed=0;
            for(unsigned x=lo(s);x<=hi(s);x++)if(member(s,x)){
                if(get(replaced,x)){changed=1;continue;}
                if(first==256)first=x;
                last=x;
            }
            if(first==256)continue;
            if(changed){
                Seg*t=take(c,9+(last-first+8)/8);
                memcpy(t,s,9);t[0]|=MASK;t[1]=first;t[2]=last-first;
                for(unsigned x=first;x<=last;x++)
                    if(member(s,x)&&!get(replaced,x))put(t+9,x-first);
                s=t;
            }
            r->v[keep++]=s;
        }
        r->n=keep;
    }
    prune(c,f);
    Run newest={0};
    while(n){
        size_t used;
        Seg*s=learn(c,p,n,&used);
        insert(c,&newest,newest.n,s);p+=used;n-=used;
    }
    add_run(c,f,0,newest);
    promote(c,f);
}
static lm_result search(C*c,Frame*f,uint32_t x){
    lm_result out={0};unsigned offset=x%256;
    for(size_t i=0;i<f->n;i++){
        Run*r=f->r+i;if(!r->n)continue;
        out.probes++;
        Seg*s=r->v[candidate(r,offset)];
        if(member(s,offset)){
            int64_t y=prediction(s,x);
            if(y){out.ppa=y;out.found=1;out.exact=!!(s[0]&EXACT);break;}
        }
    }
    prune(c,f);return out;
}
static void compact_frame(C*c,Frame*f){
    /* All memberships are disjoint; lift nonoverlapping intervals. */
    for(size_t i=1;i<f->n;i++){
        Run*r=f->r+i;
        for(size_t j=r->n;j-- >0;){
            Seg*s=r->v[j];Run*top=f->r;
            size_t k=lower(top,lo(s));
            if(k&&overlap(top->v[k-1],s))continue;
            if(k<top->n&&overlap(top->v[k],s))continue;
            insert(c,top,k,remove_at(c,r,j));
        }
    }
    prune(c,f);c->stat.compactions++;
}
