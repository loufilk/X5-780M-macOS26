// SPDX-License-Identifier: MIT
#include "X5Spirv.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <vector>

static void check(const char *name,uint32_t model){
    std::ifstream f(name,std::ios::binary|std::ios::ate);
    const auto bytes=f.tellg();
    assert(bytes>0 && bytes<65536 && bytes%4==0);
    std::vector<uint32_t> w(size_t(bytes)/4);
    f.seekg(0);f.read(reinterpret_cast<char *>(w.data()),bytes);assert(f.good());
    auto ok=[&]{return x5_spirv_main(w.data(),size_t(bytes),model);};
    assert(ok());
    for(unsigned other:{0u,4u,5u})assert(x5_spirv_main(w.data(),size_t(bytes),other)==(other==model));
    for(unsigned gap=0;gap<8;++gap){
        std::vector<unsigned char> a(size_t(bytes)+gap);
        memcpy(a.data()+gap,w.data(),size_t(bytes));
        assert(x5_spirv_main(a.data()+gap,size_t(bytes),model));
    }
    auto reject=[&](size_t i,uint32_t value){
        const auto save=w[i];w[i]=value;
        assert(!ok());w[i]=save;
    };
    reject(1,0);reject(1,0x10700);reject(1,0x10001);reject(3,1);
    unsigned changed=0;
    for(size_t i=5;i<w.size();i+=w[i]>>16){
        const auto op=w[i]&65535u;
        if(op==14){reject(i,w[i]^1);++changed;}
        if(op==15){
            reject(i+2,0);reject(i+2,w[3]);
            for(unsigned b=0;b<32;b++)reject(i+3,w[i+3]^(1u<<b));
            reject(i+4,1);++changed;
        }
        if(op==54){reject(i+2,0);reject(i+2,w[3]);++changed;}
        if(op==248){reject(i+1,w[3]);++changed;}
        if(op==56){reject(i,w[i]^1);++changed;}
    }
    assert(changed>=5 && ok());
    for(size_t i=0;i<20;i++)assert(!x5_spirv_main(w.data(),i,model));
    assert(!x5_spirv_main(w.data(),size_t(bytes)-4,model));
}
int main(){
    check("vert.spv",0);check("frag.spv",4);check("comp.spv",5);
    puts("Three Metal translations, 24 unaligned layouts and six stage swaps checked");
}
