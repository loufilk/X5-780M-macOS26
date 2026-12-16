// SPDX-License-Identifier: MIT
#pragma once
// Windows-only fixed workload oracle. Never execute shader bytes or use a GPU
// address as a CPU pointer. No command stream or buffer content leaves this process.
#include "Digest.hpp"
#include <atomic>
#include <cstring>

namespace x5transfer {
using x5client::Pin;
using x5client::sha256;
constexpr Pin copy{"copy",44,"cc78e78254cc0eb7ed8189d6efb0d3c2ebec7ac1682bb9f5bd21f8a78cd40591"};
constexpr Pin fill{"fill",48,"e07c35d9510ff30d904cc4ac7287f636017d463fd23bc0b975b5378f76e5aa4e"};
constexpr Pin init{"gfx state",960,"128a340edd33fc6b8b553df57d383210c034567d11b190bbe31896bf7524322e"};
constexpr Pin headers[]={
    {"producer",224,"4508e291ee01b1d5df5283e076f608e37c70b8ed9b0132cd50088408c605e8d0"},
    {"graphics consumer",256,"e5548ec89265c9b429e18769a7dd509022cc47f9650dd98e5f4acae16d9e7964"},
    {"compute consumer",224,"eb9bbd1d588aa13211d1f83a213e6e90939bdea60795ba3a7fc26fc8e1fc9a69"}
};
constexpr Pin bodies[]={
    {"copy and fill",416,"cd89c6660eacc5a693082a0a264ef838d086b79df095bfdfd4cca61a7c92a411"},
    {"graphics copy",256,"7cfa67046e80892286d463d16e8b690737304dd6d744b8ffe2e79987712a0047"},
    {"compute copy",256,"edc1a5ad1f140133eb85646d20e96a95a7a210b55a72060c66610df1ea67546b"}
};
constexpr uint64_t mask=(1ull<<48)-1;
constexpr uint32_t span=16384;
inline std::atomic<void *> target{nullptr};
inline uint32_t word(const uint8_t *p,unsigned i){
    uint32_t v;
    memcpy(&v,p+4*i,4);
    return v;
}
inline uint64_t address(const uint8_t *p,unsigned i){
    return word(p,i)|(uint64_t(word(p,i+1))<<32);
}
struct Views {
    const uint64_t *rows;
    unsigned count;
    uint8_t *const *mem;
    const uint8_t *find(uint64_t addr,uint32_t bytes,bool app=false) const {
        uint64_t va=addr&mask;
        if(!rows || !mem || !bytes || (addr!=va && (!(va&(1ull<<47)) || (addr|mask)!=UINT64_MAX)) ||
           bytes-1>mask-va)return nullptr;
        const uint8_t *result=nullptr;
        for(unsigned i=0;i<count;++i){
            const auto *r=rows+5*i;
            if(!r[0] || !r[2] || r[1]>mask || r[2]-1>mask-r[1] || !mem[i])return nullptr;
            if(r[1]+r[2]<=va || va+bytes<=r[1])continue;
            if(result || r[1]>va || r[2]<bytes || va-r[1]>r[2]-bytes)return nullptr;
            if(app){
                if(r[3] || r[2]!=4*span || r[4]!=0xe || mem[i]!=target.load())return nullptr;
            }else if((r[4]&0xa)!=0xa || (r[4]&4) || mem[i]==target.load())return nullptr;
            result=mem[i]+(va-r[1]);
        }
        return result;
    }
};
struct Grid {
    const uint8_t *src=nullptr;
    uint8_t *dst=nullptr;
    uint32_t groups=0,threads=0,last=0,pattern=0;
};
struct Plan {
    Grid grid[2]{};
    unsigned count=0;
    // Offsets refer to the locked GFX11 PM4 sequence. Only the linked gfx
    // initialization buffer is read, and only after pinning the caller.
    bool parse(const Views &v,const phxn_cs_ib *ib,bool gfx,bool second){
        count=0;
        if(!ib || (!gfx && !second))return false;
        unsigned route=second?(gfx?1:2):0;
        const auto &head=headers[route], &body=bodies[route];
        if(ib[0].ib_bytes!=head.bytes || ib[1].ib_bytes!=body.bytes)return false;
        const auto *h=v.find(ib[0].va_start,head.bytes);
        const auto *b=v.find(ib[1].va_start,body.bytes);
        if(!h || !b || !sha256(head,h) || !sha256(body,b))return false;
        uint32_t upper=0;
        if(gfx){
            if(word(h,0)!=0xc0023f00 || word(h,3)!=init.bytes/4)return false;
            const auto *pre=v.find(address(h,1),init.bytes);
            if(!pre || !sha256(init,pre) || word(pre,203)!=0xc0017600 || word(pre,204)!=0x20d)return false;
            upper=word(pre,205);
        }else{
            if(word(h,4)!=0xc0017600 || word(h,5)!=0x20d)return false;
            upper=word(h,6);
        }
        if(upper!=0x80)return false;
        auto *base=static_cast<const uint8_t *>(target.load());
        if(!base)return false;
        unsigned n=second?1:2,offset=gfx?0:6;
        for(unsigned i=0;i<n;++i){
            bool isFill=i==1;
            const auto &program=isFill?fill:copy;
            // SET_SH_REG PGM_LO, USER_DATA_0, NUM_THREAD, DISPATCH_DIRECT, DMA_DATA prefetch.
            unsigned threads=offset+(isFill?24:25);
            unsigned dispatch=threads+5, prefetch=dispatch+5;
            if(prefetch+7>body.bytes/4 || word(b,offset+1)!=0x20c ||
               word(b,offset+19)!=0x240 || word(b,threads+1)!=0x207 ||
               word(b,dispatch)!=0xc0031502 || word(b,dispatch+4)!=0x2047)return false;
            const auto programVA=(uint64_t(upper)<<40)|(uint64_t(word(b,offset+2))<<8);
            const auto *code=v.find(programVA,program.bytes);
            if(!code || !sha256(program,code) || word(b,prefetch+1)!=0x60200000 ||
               (address(b,prefetch+2)&mask)!=programVA ||
               address(b,prefetch+2)!=address(b,prefetch+4))return false;
            Grid &g=grid[i];
            auto args=offset+20;
            g.src=isFill?nullptr:v.find(address(b,args),span,true);
            const auto *dst=v.find(address(b,args+(isFill?0:2)),span,true);
            g.last=word(b,args+(isFill?2:4));
            g.pattern=isFill?word(b,args+3):0;
            g.groups=word(b,dispatch+1);
            g.threads=word(b,threads+2)&0xffff;
            if(g.groups!=16 || g.threads!=64 || g.last!=span-16 ||
               word(b,dispatch+2)!=1 || word(b,dispatch+3)!=1 ||
               (isFill ? g.pattern!=0xf4316729u : g.src!=base+(second?2:0)*span) ||
               dst!=base+(second?3:isFill?2:1)*span)return false;
            g.dst=static_cast<uint8_t *>(target.load())+(dst-base);
            offset=prefetch+7;
        }
        count=n;
        return true;
    }

    // This is a CPU model of only the two pinned kernels, not an ISA runtime.
    // Validate all operations first. In particular the second submission must
    // read the preceding fill from the mapped BO, never synthesize that copy.
    bool apply(bool second) const {
        auto *base=static_cast<uint8_t *>(target.load());
        if(!base || count!=(second?1u:2u))return false;
        for(unsigned i=0;i<count;++i){
            const Grid &g=grid[i];
            if(g.groups!=16 || g.threads!=64 || g.last!=span-16 ||
               g.dst!=base+(second?3:i+1)*span ||
               (i==0 ? g.src!=base+(second?2:0)*span : (g.src || g.pattern!=0xf4316729u)))return false;
            for(unsigned j=0;j<span/4;++j)if(word(g.dst,j)!=0x2a581f36u)return false;
        }
        for(unsigned i=0;i<count;++i){
            const Grid &g=grid[i];
            for(unsigned group=0;group<g.groups;++group)
                for(unsigned lane=0;lane<g.threads;++lane){
                    const auto id=(group<<6)+lane;
                    const auto off=(id<<4)<g.last?id<<4:g.last;
                    uint32_t vec[4]={g.pattern,g.pattern,g.pattern,g.pattern};
                    if(g.src)memcpy(vec,g.src+off,sizeof vec);
                    memcpy(g.dst+off,vec,sizeof vec);
                }
        }
        return true;
    }
};
} // namespace x5transfer
