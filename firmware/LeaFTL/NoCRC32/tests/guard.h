#pragma once
#include <stddef.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>
/* Guards on both sides of every project allocation. */
typedef union {struct {size_t size;uint64_t cookie;}h;max_align_t align;} GuardHead;
extern size_t active_bytes,guard_count,high_water;
static void *guard_new(size_t n,size_t len,int zero){
    if(!n||len>(SIZE_MAX-64-sizeof(GuardHead))/n)return NULL;
    size_t bytes=n*len;
    GuardHead*g=malloc(sizeof *g+64+bytes);if(!g)return NULL;
    g->h.size=bytes;g->h.cookie=0xf3a7d685ULL;
    uint8_t *p=(uint8_t*)(g+1)+32;
    memset(p-32,0xad,32);memset(p+bytes,0xda,32);
    memset(p,zero?0:0x5a,bytes);
    active_bytes+=bytes;if(active_bytes>high_water)high_water=active_bytes;
    guard_count++;return p;
}
static void guard_free(void*ptr){
    if(!ptr)return;
    uint8_t*p=ptr;GuardHead*g=((GuardHead*)(p-32))-1;
    if(g->h.cookie!=0xf3a7d685ULL)abort();
    size_t len=g->h.size;
    for(int i=0;i<32;i++)if(p[i-32]!=0xad||p[len+i]!=0xda)abort();
    if(active_bytes<len)abort();
    active_bytes-=len;g->h.cookie=0;free(g);
}
#define malloc(n) guard_new(1,n,0)
#define calloc(n,l) guard_new(n,l,1)
#define free(p) guard_free(p)
