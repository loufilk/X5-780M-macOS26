// SPDX-License-Identifier: MIT
#include "CodecPattern.hpp"
#include <cassert>
#include <cstdio>
#include <vector>

int main(){
    using namespace x5codec;
    unsigned tested=0;
    for(unsigned bits:{8u,10u})for(unsigned i=0;i<frames;i++)for(unsigned p=0;p<2;p++){
        const auto n=width/(p+1),rows=height/(p+1);
        for(unsigned pad:{0u,1u,64u}){
            const auto step=bits==10?2u:1u,stride=width*step+pad;
            std::vector<uint8_t> pixels(stride*rows+32,0xcd);
            auto run=[&](bool fill,unsigned index){
                return surface(pixels.data(),stride,rows,n,bits,p,index,fill);
            };
            assert(run(true,i) && run(false,i));
            assert(!run(true,frames));
            if(!p)assert(!run(false,(i+1)%frames));
            assert(!surface(nullptr,stride,rows,n,bits,p,i,true));
            assert(!surface(pixels.data(),width*step-1,rows,n,bits,p,i,true));
            assert(!surface(pixels.data(),stride,rows,n+1,bits,p,i,false));
            const unsigned k=stride*16+33*step-1;
            pixels[k]+=18;
            assert(run(false,i));
            pixels[k]++;
            assert(!run(false,i));
            for(unsigned j=stride*rows;j<pixels.size();j++)assert(pixels[j]==0xcd);
            tested++;
        }
    }
    assert(tested==36);
    puts("36 NV12/P010 plane, stride, tolerance and guard cases passed");
}
