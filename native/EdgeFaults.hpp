// SPDX-License-Identifier: MIT
#pragma once
#include "EdgePackets.hpp"
#include <vector>
namespace edgepackets {
// Run only on the already validated in-process fixture. Change owned copies,
// never active buffers. Check geometry independently of the full digest.
inline unsigned faults(const Views &v,const Work &ok,unsigned shape){
    std::vector<uint8_t> data(ok.body,ok.body+ok.bytes);
    std::vector<uint8_t *> maps(v.mem,v.mem+v.count);
    Views other{v.rows,v.count,maps.data()};
    Work test=ok;
    test.body=data.data();
    unsigned total=0;
    auto geometry=[&](unsigned index){
        auto &high=data.at(index*4+3);
        high^=0x40;
        assert(!test.coverage(shape));
        high^=0x40;
        ++total;
    };
    for(unsigned k=0;k<ok.bytes/4;){
        uint32_t op=word(ok.body,k);
        unsigned n=op==0x80000000?1:2+((op>>16)&0x3fff);
        assert(n<=ok.bytes/4-k);
        if(op==0xc0037600 && (word(ok.body,k+1)==0x207 || word(ok.body,k+1)==0x24a)){
            for(unsigned j=2;j<5;j++)geometry(k+j);
        }else if(op==0xc0097600 && word(ok.body,k+1)==0x241){
            for(unsigned j=2;j<11;j++)geometry(k+j);
        }else if(op==0xc0031502){
            for(unsigned j=1;j<5;j++)geometry(k+j);
        }else if(op==0xc0055000){
            for(unsigned j=1;j<7;j++){
                auto &byte=data.at((k+j)*4);
                byte^=1;
                assert(!test.programsMatch(v,shape));
                byte^=1;
                ++total;
            }
            uint64_t at=address(ok.body,k+2)&mask;
            unsigned bytes=word(ok.body,k+6)&0x3ffffff;
            bool changed=false;
            for(unsigned i=0;i<v.count;i++){
                const uint64_t *r=v.rows+5*i;
                if(at<r[1] || at-r[1]>=r[2])continue;
                assert(r[2]<=8*1024*1024 && bytes && at-r[1]+bytes<=r[2] && !changed);
                std::vector<uint8_t> copyMap(v.mem[i],v.mem[i]+r[2]);
                maps[i]=copyMap.data();
                assert(test.programsMatch(other,shape));
                for(unsigned b:{0u,bytes/2,bytes-1}){
                    auto &value=copyMap.at(size_t(at-r[1])+b);
                    value^=1;
                    assert(!test.programsMatch(other,shape));
                    value^=1;
                    ++total;
                }
                maps[i]=v.mem[i];changed=true;
            }
            assert(changed);
        }
        k+=n;
    }
    assert(test.coverage(shape) && test.programsMatch(other,shape));
    assert(total==16*ok.launches+12*ok.codeCount);
    return total;
}
}
