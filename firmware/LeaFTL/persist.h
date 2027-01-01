#pragma once
#include "media.h"
void publish_stats(void);
void halt_ftl(unsigned) __attribute__((noreturn));
void mount_media(void);
void relocate_block(unsigned die,unsigned block);
unsigned queue_copy(unsigned die,unsigned block,unsigned x,unsigned v);
void forget_page(unsigned v);
void publish_page(unsigned x,unsigned v,int gc);
void drain_dirty(void);
void record_page(void*,unsigned,unsigned);
int check_data_tag(void*,unsigned,unsigned);
void verify_tag(void*,unsigned,unsigned);
unsigned resolve_page(unsigned,int64_t);
void plan_neighbors(const unsigned *order,unsigned n);
void clear_plan(void);
void start_index(lm_store);
unsigned lookup_page(unsigned);
