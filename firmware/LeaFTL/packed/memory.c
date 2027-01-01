#include "memory.h"
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <float.h>
#include <setjmp.h>
#include <limits.h>
_Static_assert(sizeof(float)==4 && FLT_MANT_DIG==24 && FLT_MAX_EXP==128,"binary32");
_Static_assert(CHAR_BIT==8 && sizeof(double)==8,"numeric format");

/* Each segment has one metadata byte followed by exactly 5 or 8 payload
   bytes, then ceil(span/8) bytes only for irregular LPA spacing.
   No native struct padding or unaligned floating point access. */
typedef uint8_t Seg;
enum { SINGLE=1, EXACT=2, MASK=4 };
typedef struct { Seg **v; size_t n,cap; } Run;
typedef struct { Run *r; size_t n,cap; } Frame;
#include "pool.inc"
static unsigned lo(const Seg*s){return s[1];}
static unsigned hi(const Seg*s){return s[1]+((s[0]&SINGLE)?0:s[2]);}
static unsigned payload(const Seg*s){return s[0]&SINGLE?5:8;}
static unsigned bitmap(const Seg*s){return s[0]&MASK?(hi(s)-lo(s)+8)/8:0;}
static unsigned get(const uint8_t*b,unsigned i){return (b[i/8]>>(i%8))&1;}
static void put(uint8_t*b,unsigned i){b[i/8]|=(uint8_t)(1u<<(i%8));}
static uint16_t encode(C*c,double x){
    /* Positive slopes for sorted, contiguous PPA allocation. */
    if(!(x>0 && x<65520))fail(c);
    int e;frexp(x,&e);
    if(e< -13)e=-13;
    unsigned m=(unsigned)nearbyint(ldexp(x,11-e));
    if(!m)fail(c);
    return (uint16_t)(((e+13)<<10)+m);
}
static double decode(uint16_t q){
    unsigned e=q>>10;
    return e?ldexp(1024+(q&1023),(int)e-25):ldexp(q,-24);
}
static double slope(const Seg*s){
    if(s[0]&SINGLE)return 1;
    uint16_t v;memcpy(&v,s+3,2);return decode(v);
}
static int64_t prediction(const Seg*s,uint32_t x){
    if(s[0]&SINGLE){uint32_t y;memcpy(&y,s+2,4);return y;}
    float b;memcpy(&b,s+5,4);
    return (int64_t)nearbyint(slope(s)*x+(double)b);
}
static unsigned stride(const Seg*s){return (unsigned)nearbyint(1.0/slope(s));}
static int member(const Seg*s,unsigned x){
    if(x<lo(s)||x>hi(s))return 0;
    return s[0]&MASK?get(s+9,x-lo(s)):(x-lo(s))%stride(s)==0;
}
static size_t charge(const Seg*s){
    if(lo(s)==hi(s))return 5;
    size_t cost=8;
    if(s[0]&MASK)for(unsigned i=1;i<hi(s)-lo(s);i++)
        cost+=get(s+9,i)!=get(s+9,i-1);
    return cost;
}
typedef struct {double k,b;} Line;
static Line line(double x,double y,double u,double v){
    double k=(v-y)/(u-x);return (Line){k,y-k*x};
}
static double at(Line l,double x){return l.k*x+l.b;}
static Seg *learn(C*c,const lm_pair*p,size_t n,size_t*len){
    if(n==1){
        Seg*s=take(c,6);s[0]=SINGLE|EXACT;s[1]=(uint8_t)p->lpa;
        memcpy(s+2,&p->ppa,4);*len=1;return s;
    }
    double g=c->gamma,x=p->lpa,y=p->ppa,u=p[1].lpa,v=p[1].ppa;
    Line l=line(x,y+g,u,v-g),h=line(x,y-g,u,v+g);
    double a=(l.b-h.b)/(h.k-l.k),b=(h.k*l.b-l.k*h.b)/(h.k-l.k);
    size_t i=2;int irr=0;
    for(;i<n;i++){
        x=p[i].lpa;y=p[i].ppa;
        if(!(y>at(l,x)&&y<at(h,x)))break;
        if(y+g<at(h,x))h=line(a,b,x,y+g);
        if(y-g>at(l,x))l=line(a,b,x,y-g);
        if(p[i].lpa-p[i-1].lpa!=p[1].lpa-p[0].lpa)irr=1;
    }
    *len=i;
    unsigned span=p[i-1].lpa-p->lpa;
    uint16_t k=encode(c,(l.k+h.k)*0.5);
    float intercept=(float)(b-a*decode(k));
    if(!isfinite(intercept)||fabsf(intercept)>1e15f)fail(c);
    Seg*s=take(c,9+(irr?(span+8)/8:0));
    s[0]=EXACT|(irr?MASK:0);s[1]=(uint8_t)p->lpa;s[2]=(uint8_t)span;
    memcpy(s+3,&k,2);memcpy(s+5,&intercept,4);
    for(size_t j=0;j<i;j++){
        if(irr)put(s+9,p[j].lpa-p->lpa);
        int64_t delta=prediction(s,p[j].lpa)-p[j].ppa;
        /* Quantization must satisfy both the requested tolerance and the
           four-page correction window of the board. */
        if(delta < -4 || delta > 4 || delta < -g || delta > g)
            return learn(c,p,1,len);
        if(delta)s[0]&=~EXACT;
    }
    return s;
}
#include "runs.inc"
#include "cache.inc"
