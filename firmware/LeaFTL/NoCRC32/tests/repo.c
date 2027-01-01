#define main recovery_main
#include "recovery.c"
#undef main
#include "../persist.c"
int main(void){
    reset();
    for(unsigned i=0;i<1024;i++){
        present[i]=1;REV(i)=1023-i;
    }
    for(unsigned i=0;i<1024;i++){
        record_page(data[i]+PAGE_BYTES,REV(i),i);
        Window w;memcpy(&w,data[i]+PAGE_BYTES+WINDOW_OFF,sizeof w);
        assert(w.crc==checksum(&w,offsetof(Window,crc)));
        for(int j=0;j<OOB_COUNT;j++){
            int v=(int)i+j-OOB_CONTEXT;
            assert(w.lpn[j]==(v>=0&&v/256==(int)i/256?REV(v):LSA_NONE));
        }
    }
    uint8_t *s=data[1]+PAGE_BYTES;
    assert(check_data_tag(s,1022,1));
    assert(!check_data_tag(s,1023,1)&&last_kind==2);
    data[1][9]^=1;
    assert(check_data_tag(s,1022,1));
    data[1][9]^=1;s[20]^=1;
    assert(!check_data_tag(s,1022,1)&&last_kind==1);
    s[20]^=1;assert(check_data_tag(s,1022,1)&&faults==2);
    /* Reused entry with a previous valid tag, then a shifted transfer. */
    uint8_t tmp[SPARE_BYTES+8]={0};
    Tag bad;
    memcpy(&bad,s+16,sizeof bad);
    bad.map_crc_or_marker^=1;
    bad.header_crc=checksum(&bad,offsetof(Tag,header_crc));
    memcpy(tmp+16,&bad,sizeof bad);
    assert(!check_data_tag(tmp,1022,1)&&last_kind==1);
    seal(tmp,data[1],DATA_MAGIC,3840,3840,3841);
    assert(!check_data_tag(tmp,0,0));
    memset(tmp+16,0,4);
    assert(!check_data_tag(tmp,0,0));
    seal(tmp+8,data[1],DATA_MAGIC,0,0,1);
    assert(!check_data_tag(tmp,0,0));
    seal(tmp,data[1],DATA_MAGIC,0,0,1);
    assert(check_data_tag(tmp,0,0));
    unsigned actual,predicted;
    while(scanf("%u %u",&actual,&predicted)==2){
        unsigned h=repo_hits,n=repo_reads;
        unsigned y=resolve_page(1023-actual,predicted);
        printf("%u %u %u %u\n",y,repo_hits-h,repo_reads-n,history.count);
    }
    assert(repo_neighbor_hits>0);
    memset(&history,0,sizeof history);
    unsigned old=repo_fallbacks;
    data[10][PAGE_BYTES+WINDOW_OFF+8]^=1;
    assert(resolve_page(REV(11),10)==11&&repo_fallbacks==old+1);
    assert(resolve_page(REV(0),2)==0);
    assert(resolve_page(REV(255),266)==255);
    assert(resolve_page(REV(512),502)==512);
    close_index();return 0;
}
