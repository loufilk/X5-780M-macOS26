// SPDX-License-Identifier: MIT
#pragma once
// Run on the first producer/consumer pair in each test process. Mutations
// affect local copies of the test mappings, never the active command stream.
#include "Transfer.hpp"
#include <vector>
namespace x5transfer {
inline unsigned faults(const Views &v,const phxn_cs_ib *ib,bool gfx,bool second,const Plan &good){
    std::vector<uint8_t *> mem(v.mem,v.mem+v.count);
    std::vector<uint64_t> rows(v.rows,v.rows+v.count*5);
    const Views alt{rows.data(),v.count,mem.data()};
    auto *app=static_cast<const uint8_t *>(target.load());
    std::vector<uint8_t> original(app,app+4*span);
    unsigned caught=0;
    auto reject=[&](const phxn_cs_ib *req){
        Plan other;
        assert(!other.parse(alt,req,gfx,second) && other.count==0);
        ++caught;
    };
    auto mutate=[&](uint64_t addr,uint32_t bytes){
        auto *p=v.find(addr,bytes);
        assert(p);
        for(unsigned i=0;i<v.count;++i){
            const auto *r=v.rows+5*i;
            if((addr&mask)<r[1] || (addr&mask)-r[1]>=r[2])continue;
            assert(r[2]<=0x40000 && p==v.mem[i]+((addr&mask)-r[1]));
            std::vector<uint8_t> privateCopy(v.mem[i],v.mem[i]+r[2]);
            mem[i]=privateCopy.data();
            for(unsigned b=0;b<bytes;++b){
                auto &byte=privateCopy[(addr&mask)-r[1]+b];
                byte^=1;
                reject(ib);
                byte^=1;
            }
            mem[i]=v.mem[i];
            return;
        }
        assert(false);
    };
    for(unsigned i=0;i<2;++i)mutate(ib[i].va_start,ib[i].ib_bytes);
    if(gfx)mutate(address(v.find(ib[0].va_start,ib[0].ib_bytes),1),init.bytes);
    mutate(0x800000000000ull,copy.bytes);
    if(!second)mutate(0x800000000100ull,fill.bytes);
    phxn_cs_ib pair[2]={ib[0],ib[1]};
    pair[0].va_start^=1ull<<54;
    reject(pair);
    pair[0]=ib[0];
    pair[1].ib_bytes-=4;
    reject(pair);
    for(unsigned i=0;i<v.count;++i)if(v.mem[i]==app){
        for(unsigned field=0;field<5;++field){
            auto &x=rows[5*i+field];
            auto saved=x;
            x=field==3?4096:0;
            reject(ib);
            x=saved;
        }
        mem[i]=nullptr;
        reject(ib);
        mem[i]=v.mem[i];
    }
    auto late=good;
    late.grid[late.count-1].last^=16;
    assert(!late.apply(second));
    ++caught;
    assert(!memcmp(original.data(),app,4*span));
    return caught;
}
} // namespace x5transfer
