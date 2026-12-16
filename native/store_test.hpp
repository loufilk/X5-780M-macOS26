// SPDX-License-Identifier: MIT
#include "X5Store.h"
#include <algorithm>
namespace store_test {
static int fault,created,writes,closed,published,removed;
static uint8_t input[257],shadow[257],live[257];
static size_t pos;
static int create(char *f){
    assert(!strcmp(f,"cache/key.x5-XXXXXX"));
    ++created;
    if(fault==1)return -1;
    strcpy(f,"cache/key.x5-sample");
    return 9;
}
static ptrdiff_t append(int fd,const void *p,size_t n){
    assert(fd==9 && !closed && !published && n==sizeof(input)-pos);
    ++writes;
    if(fault==2 || (fault==3 && writes==3)){errno=EINTR;return -1;}
    if(fault==4 && writes==4){errno=ENOSPC;return -1;}
    if(fault==5)return 0;
    if(fault==6)return n+1;
    n=std::min(n,size_t(11));
    memcpy(shadow+pos,p,n);
    pos+=n;
    return n;
}
static int close(int fd){assert(fd==9 && ++closed==1);return fault==7?-1:0;}
static int publish(const char *a,const char *b){
    assert(!strcmp(a,"cache/key.x5-sample") && !strcmp(b,"cache/key"));
    assert(closed==1 && pos==sizeof(input) && !memcmp(input,shadow,pos));
    if(fault==8)return -1;
    ++published;memcpy(live,shadow,pos);
    return 0;
}
static int discard(const char *s){
    assert(!strcmp(s,"cache/key.x5-sample") && closed==1 && !published);
    ++removed;return 0;
}
static void check(){
    X5StoreIO io={create,append,close,publish,discard};
    assert(!x5_store_entry(&io,nullptr,input,1));
    assert(!x5_store_entry(&io,"",input,1));
    assert(!x5_store_entry(&io,"cache/",input,1));
    assert(!x5_store_entry(&io,"cache/key",nullptr,1));
    assert(!x5_store_entry(&io,"cache/key",input,0) && !created);
    for(unsigned i=0;i<sizeof(input);++i)input[i]=uint8_t(i+1);
    for(fault=0;fault<9;fault++){
        pos=0;created=writes=closed=published=removed=0;
        memset(live,0,sizeof(live));memset(shadow,0,sizeof(shadow));
        const int ok=fault==0 || fault==3;
        assert(x5_store_entry(&io,"cache/key",input,sizeof(input))==ok);
        assert(created==1 && closed==(fault!=1) && published==ok && removed==closed-ok);
        if(ok)assert(!memcmp(live,input,sizeof(input)));
        else for(auto b:live)assert(!b);
        if(fault==2)assert(writes==17);
    }
    puts("14 cache transactions verified with bounded interrupts and short writes");
}
}
