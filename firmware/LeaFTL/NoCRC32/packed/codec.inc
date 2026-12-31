/* Wire layout: u16 frame bytes; per run: u16(count:9, first tag:3, last:1),
   3-bit tags for remaining segments, then the payloads and optional bitmaps.
   LE targets only. Scratch contains native pointer arrays for one operation. */
static size_t tags(size_t n){return n?(3*(n-1)+7)/8:0;}
static uint8_t*pack(C*c,const Frame*f,size_t*price){
    size_t n=2,cost=4;
    for(size_t i=0;i<f->n;i++){
        Run*r=f->r+i;if(r->n>256)fail(c);
        n+=2+tags(r->n);
        for(size_t j=0;j<r->n;j++){
            Seg*s=r->v[j];n+=payload(s)+bitmap(s);cost+=charge(s);
        }
        if(n>UINT16_MAX||cost>UINT16_MAX)fail(c);
    }
    if(n<8)fail(c);
    uint8_t*b=take(c,n),*p=b+2;w16(b,n);
    for(size_t i=0;i<f->n;i++){
        Run*r=f->r+i;
        unsigned h=r->n|(i+1==f->n?4096:0);
        if(r->n)h|=r->v[0][0]<<9;
        w16(p,h);p+=2;
        uint8_t*t=p;p+=tags(r->n);
        for(size_t j=0;j<r->n;j++){
            Seg*s=r->v[j];
            if(j)for(unsigned k=0;k<3;k++)if(s[0]&(1u<<k))put(t,(j-1)*3+k);
            unsigned m=payload(s)+bitmap(s);memcpy(p,s+1,m);p+=m;
        }
    }
    *price=cost;return b;
}
/* Run scan can measure the resident representation without unpacking it. */
static void scan(C*c,const uint8_t*b,Frame*f,lm_stats*stats){
    const uint8_t*p=b+2,*end=b+u16(b);
    if(u16(b)<8)fail(c);
    int last=0;
    while(!last){
        if(end-p<2)fail(c);
        unsigned h=u16(p),n=h&511;p+=2;last=h&4096;
        if(n>256||h&0xe000||end-p<(ptrdiff_t)tags(n))fail(c);
        const uint8_t*t=p;p+=tags(n);
        if(stats){stats->runs+=2;stats->flags+=tags(n);}
        Run r={f?take(c,n*sizeof(Seg*)):NULL,n,n};
        for(unsigned j=0;j<n;j++){
            unsigned tag=(h>>9)&7;
            if(j){
                tag=0;
                for(unsigned k=0;k<3;k++)tag|=get(t,(j-1)*3+k)<<k;
            }
            unsigned plen=tag&SINGLE?5:8;
            if((size_t)(end-p)<plen || ((tag&MASK)&&(tag&SINGLE)))fail(c);
            unsigned bytes=tag&MASK?(p[1]+8)/8:0;
            if((size_t)(end-p)<plen+bytes)fail(c);
            if(f){
                Seg*s=take(c,1+plen+bytes);r.v[j]=s;
                s[0]=tag;memcpy(s+1,p,plen+bytes);
                if(hi(s)>255||(!(tag&SINGLE)&&!(slope(s)>0&&slope(s)<=1)))fail(c);
            }
            if(stats){
                stats->segments++;stats->payload+=plen;stats->bitmap+=bytes;
                stats->singletons+=!!(tag&SINGLE);stats->bitmaps+=!!bytes;
            }
            p+=plen+bytes;
        }
        if(f)add_run(c,f,f->n,r);
    }
    if(p!=end)fail(c);
    if(stats)stats->runs+=2;
}
static void unpack(C*c,unsigned id,Frame*f){
    if(c->d.off[id]!=NONE)scan(c,c->pool+c->d.off[id],f,NULL);
}
