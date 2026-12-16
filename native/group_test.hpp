// SPDX-License-Identifier: MIT
#include "X5Group.h"
namespace groups {
static unsigned begin,end;
static void sizes(const uint32_t *data,uint32_t count){
    if(!count){assert(!data && begin==end+1);++end;return;}
    assert(begin==end && count==32 && data[31]==32 && data[0]==64);++begin;
}
static bool path(unsigned error){
    X5Group g __attribute__((cleanup(x5_group_end))) = {};
    assert(x5_group_begin(&g,nullptr));
    if(error==1)return false;
    assert(x5_group_add(&g,"0",64,96) && x5_group_add(&g,"31",32,96));
    assert(!x5_group_begin(&g,nullptr));
    if(error==2)return false;
    assert(x5_group_begin(&g,sizes));
    assert(!x5_group_begin(&g,sizes) && !x5_group_assign(&g,0,0,96));
    if(error==3)return false;
    if(error==4){x5_group_end(&g);return false;}
    return true;
}
static void test(){
    for(unsigned i=0;i<5;++i)assert(path(i)==(i==0) && begin==end);
    assert(begin==3);
    for(unsigned i=0;i<32;++i){
        X5Group g{};
        char key[4];
        snprintf(key,sizeof key,"%u",i);
        for(unsigned n=0;n<=256;n++){
            assert(bool(x5_group_add(&g,key,n,240))==bool(n && n<=240 && !(n&15)));
            if(g.count){
                assert(g.count==i+1 && g.total==n && !x5_group_add(&g,key,16,240));
                assert(x5_group_assign(&g,i,0,240) && !g.count && !g.total);
            }
        }
        assert(!x5_group_add(&g,key,UINT64_MAX-15,UINT32_MAX));
    }
    X5Group g{};
    for(auto key:{"","01","32","-1","33","0x1","1 ","9999","a","0x0"})
        assert(!x5_group_add(&g,key,16,4096));
    assert(x5_group_add(&g,"30",UINT32_MAX-15,UINT32_MAX));
    assert(!x5_group_add(&g,"0",16,UINT32_MAX));
    assert(g.count==31 && g.total==UINT32_MAX-15 && !g.lengths[0]);
    puts("8224 threadgroup length cases and five cleanup paths checked");
}
}
