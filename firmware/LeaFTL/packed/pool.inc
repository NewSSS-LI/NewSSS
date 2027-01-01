/* Offset directory, no in-use block headers. Only free extents carry links. */
enum { COUNT=32768, NIL=65535 };
#define NONE UINT32_MAX
typedef struct {
    uint32_t off[COUNT],gtd[COUNT];
    uint16_t prev[COUNT],next[COUNT],cost[COUNT];
    uint8_t dirty[COUNT/8];
} Directory;
_Static_assert(sizeof(Directory)==452*1024,"directory");
typedef struct Page {struct Page *link; size_t left; uint8_t data[];} Page;
struct lm_cache {
    Directory d;
    uint8_t work_a[32],work_b[32]; /* reused only during one merge */
    uint16_t first,last;
    uint32_t cap,end,holes;
    size_t limit,used,scratch;
    double gamma;
    uint8_t *pool;
    Page *pages;
    lm_store io;
    lm_stats stat;
    int failed;
    jmp_buf abort_op;
};
typedef lm_cache C;
static void fail(C*c){c->failed=1;longjmp(c->abort_op,1);}
static uint16_t u16(const uint8_t*p){uint16_t x;memcpy(&x,p,2);return x;}
static void w16(uint8_t*p,uint16_t x){memcpy(p,&x,2);}
static uint32_t u32(const uint8_t*p){uint32_t x;memcpy(&x,p,4);return x;}
static void w32(uint8_t*p,uint32_t x){memcpy(p,&x,4);}
static void peak(C*c){
    size_t total=sizeof *c+c->cap+c->scratch;
    if(total>c->stat.peak_request)c->stat.peak_request=total;
    if(c->scratch>c->stat.scratch_peak)c->stat.scratch_peak=c->scratch;
}
/* Scratch is scoped to one frame operation. No allocator prefix per object. */
static void *take(C*c,size_t n){
    if(!n)return NULL;
    size_t a=sizeof(void*);
    if(n>SIZE_MAX-sizeof(Page)-a)fail(c);
    n=(n+a-1)&~(a-1);
    if(!c->pages||c->pages->left<n){
        size_t sz=n<4096?4096:n;
        Page*p=calloc(1,sizeof(Page)+sz);if(!p)fail(c);
        p->left=sz;p->link=c->pages;c->pages=p;
        c->scratch+=sizeof(Page)+sz;peak(c);
    }
    c->pages->left-=n;return c->pages->data+c->pages->left;
}
static void reset(C*c){
    while(c->pages){Page*p=c->pages;c->pages=p->link;free(p);}
    c->scratch=0;
}
static void *grow(C*c,const void*old,size_t n,size_t m){
    void*p=take(c,m);if(n)memcpy(p,old,n);return p;
}
/* Append resized frames, then reclaim holes in one bounded pass.
   An in-progress replacement has no live offset until reserve returns. */
static void release(C*c,uint32_t off){
    c->holes+=u16(c->pool+off);
}
static uint32_t reserve(C*c,uint32_t len){
    if(c->end>UINT32_MAX-len-4095)fail(c);
    if(c->end+len>c->cap){
        uint32_t need=c->end-c->holes+len;
        uint32_t cap=c->cap;
        if(need>cap || c->holes<cap/8){
            uint64_t next=(uint64_t)need+need/4+4095;
            if(next>UINT32_MAX)fail(c);
            cap=(uint32_t)next&~4095u;
        }
        uint8_t*p=malloc(cap);if(!p)fail(c);
        uint32_t end=0;
        for(unsigned i=c->first;i!=NIL;i=c->d.next[i]){
            uint32_t at=c->d.off[i];
            if(at==NONE)continue;
            unsigned size=u16(c->pool+at);
            if(size>cap-end){free(p);fail(c);}
            memcpy(p+end,c->pool+at,size);c->d.off[i]=end;end+=size;
        }
        if(end+len!=need){free(p);fail(c);}
        c->scratch+=cap;peak(c);c->scratch-=cap;
        free(c->pool);c->pool=p;c->cap=cap;c->end=end;c->holes=0;
    }
    uint32_t off=c->end;c->end+=len;return off;
}
