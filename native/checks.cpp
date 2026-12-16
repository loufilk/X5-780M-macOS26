#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "X5Boot.hpp"
#include "X5Payloads.hpp"
int main(){
    {
        uint64_t input[7]={5,1,2,3,4,5,6};
        uint32_t out[6]={};
        assert(x5::pspWords(input,7,out) && out[5]==6);
        for(auto &v:input){v+=1ull<<32;assert(!x5::pspWords(input,7,out));v-=1ull<<32;}
        assert(!x5::pspWords(input,6,out) && !x5::pspWords(nullptr,7,out));
        uint32_t slot=0;
        for(uint32_t p=0;p<2048;p++){
            bool valid=p<1024 && p%16==0;
            assert(x5::pspSlot(p,1024,16,1,slot)==valid);
            if(valid)assert(slot==p/16);
        }
        assert(!x5::pspSlot(0,1024,16,UINT32_MAX,slot));
        assert(!x5::pspSlot(0,1024,0,1,slot) && !x5::pspSlot(0,1023,16,1,slot));
    }
    {
        for(unsigned i=0;i<18;i++){
            const auto &p=x5::payloads[i];
            assert(p.size && !((p.size|p.offset)&3) && p.offset+p.size<=0x1000000);
            for(unsigned j=0;j<i;j++)assert(x5::payloads[j].kind!=p.kind);
        }
    }
    puts("X5 host checks passed");
}
