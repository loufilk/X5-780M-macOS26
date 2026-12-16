// SPDX-License-Identifier: MIT
#pragma once
// Offline, fixed GFX11 mock profile only. Never map real GPU memory or submit
// packets. All references resolve through views owned by the host test.
#include "EdgePackets.hpp"
#include "X5Relay.h"
#include "X5Readback.h"
#include <vector>

namespace relaypackets {
using namespace x5transfer;
constexpr Pin streams[]={
    {"streams 0",224,"4508e291ee01b1d5df5283e076f608e37c70b8ed9b0132cd50088408c605e8d0"},
    {"streams 1",224,"5280062a6358282e210af0a8ce0cb6b99d735aaaab7adaf3ae69588837441e8f"},
    {"streams 2",224,"eb9bbd1d588aa13211d1f83a213e6e90939bdea60795ba3a7fc26fc8e1fc9a69"},
    {"streams 3",1632,"fb22f3613924f9723964a00c4f0b358670f0e249a3b784fab4f71fa1076347d1"},
    {"streams 4",1632,"f4088a243824c41778f07b7f0a8dce0b14e59cb7f53c4460e8e71dc5dbda191f"},
    {"streams 5",288,"090d7ec5472eba2ec21cd81a9a6bc8cf475faed681e1cee7f45babfd464cacfe"},
    {"streams 6",288,"0d7a4000e045a934f1438fc89b4b81afb2b623f932ef222d9bc4fde257870dbd"},
    {"streams 7",480,"f63ef88d64d5fbc1f87c3fb1c14880eaff3d8d1a0a0726f082589e9bfeb89d5d"},
    {"streams 8",864,"7018dd8bdae85df9b64234afb4916438b7920d89cc697364f3f0ddd50e2508a9"},
    {"streams 9",224,"de416bba4d2dc45b94cb980ab52ff8b12d3b6452a9084aead391c5247b21c2ad"},
    {"streams 10",256,"d3f91c4afae5c3320f5e0c58599feb2fab20866765cfe38bc6cbbcf2867b4255"},
    {"streams 11",256,"7e1b389ffa2b45f34f7858e1f708671ab8922f6a3e4715e6e0c7eb80e83d241d"},
    {"streams 12",1696,"ff66785a1c5e7614000d06465339fca2cde533d5f8c0b1615ae44b7448aa436d"},
    {"streams 13",1696,"6915f76114446bfda1fcdb3d59532fbe7f36453593c2348f5fe0b67ad4d265ce"},
    {"streams 14",288,"633af0a070ffa4aae93f1932681ad12b31fc65d93373129100f535ae1fbf4c20"},
    {"streams 15",288,"e61e43cb37f1a661f0fae6183e4cf3c110a76a18315731e0a9af30b340a5cd19"},
    {"streams 16",480,"b51d66b1fcaa968badef65ae5d5d6a665d86460dd12a58bee8f82ceef6a5dfe6"},
    {"streams 17",896,"43fbfd1319530ffa0c5b48fea86b2dc319777e6ad5d283a8c7ac5ee3bfc5ee34"},
};
constexpr Pin generator{"relay",832,"4bae2ed29a29b82022aaf1666f8d3d5ea410af3be654bd30d461b9d5c5f566ab"};
// Mesa PKT3_NOP_PAD uses 0x3fff for a header-only NOP.
constexpr unsigned packetWords(uint32_t op){
    return op==0x80000000 || op==0xffff1000?1:2+((op>>16)&0x3fff);
}
struct Plan {
    const uint8_t *body=nullptr;
    uint32_t bytes=0;
    unsigned shape=0,bindings=0;
    bool graphics=false,consume=false;
    uint64_t base=0;
    // An overlapping second map or a different host buffer cannot stand in
    // for this request's indirect buffer, even if the PM4 digest is correct.
    bool resolve(const Views &v){
        auto app=static_cast<const uint8_t *>(target.load());
        if(!app || !v.rows || !v.mem || shape>=X5_EDGE_N || !v.count)return false;
        constexpr uint64_t length=((3*X5_BYTES+4095u)/4096)*4096u;
        base=0;
        for(unsigned i=0;i<v.count;i++){
            auto r=v.rows+5*i;
            if(!r[0] || !r[1] || !r[2] || r[1]>mask || r[2]-1>mask-r[1] || !v.mem[i])return false;
            if(app==v.mem[i]){
                if(base || r[3] || r[2]!=length || r[4]!=0xe || (r[1]&4095))return false;
                base=r[1];
            }
        }
        if(!base || !(base&(1ull<<47)))return false;
        for(unsigned i=0;i<v.count;i++){
            auto r=v.rows+5*i;
            if(v.mem[i]!=app && r[1]<base+length && base<r[1]+r[2])return false;
        }
        // All GPU-written counts must still be zero here. No host dispatch
        // emulation is allowed to populate the indirect buffer.
        uint32_t seed[40]={};
        for(unsigned i=0;i<3;i++){
            seed[i]=x5_edge_shapes[shape].grid[i];
            seed[i+4]=x5_edge_shapes[shape].local[i];
        }
        return !memcmp(app+X5_RELAY_OFFSET,seed,sizeof seed);
    }

    bool decode(const Views &v){
        if(!body || bytes%4 || !bytes || bytes>1696 || shape>=X5_EDGE_N || !base)return false;
        const auto &s=x5_edge_shapes[shape];
        const unsigned start=edgepackets::programStart[shape],limit=edgepackets::programStart[shape+1];
        unsigned region=0,phase=0;
        uint64_t addressOfCode=0,argument=0;
        bindings=0;
        for(unsigned k=0;k<bytes/4;){
            const unsigned op=word(body,k),n=packetWords(op);
            if((op>>30)<2 || n>bytes/4-k)return false;
            if(op==0xc0017600 && word(body,k+1)==0x20c){
                if(phase || (consume?start+bindings>=limit:bindings!=0))return false;
                // Match only regions with a non-empty dispatch in all axes.
                if(consume){
                    while(region<8){
                        bool active=true;
                        for(unsigned a=0;a<3;a++){
                            unsigned groups=(region&(1u<<a))?s.grid[a]%s.local[a]:s.grid[a]/s.local[a];
                            if(!groups)active=false;
                        }
                        if(active)break;
                        ++region;
                    }
                    if(region==8)return false;
                    argument=(base+X5_RELAY_OFFSET+32+16*region)|~mask;
                }
                addressOfCode=(UINT64_C(0x80)<<40)|(uint64_t(word(body,k+2))<<8);
                phase=1;
            }else if(op==0xc0037600 && word(body,k+1)==0x207){
                if(phase!=1)return false;
                for(unsigned a=0;a<3;a++){
                    unsigned local=consume?((region&(1u<<a))?s.grid[a]%s.local[a]:s.local[a]):(a?1u:8u);
                    if(!local || word(body,k+2+a)!=local)return false;
                }
                phase=2;
            }else if(op==0xc0067600 && word(body,k+1)==0x241){
                const uint32_t pc[6]={0,0,0,7,0,0};
                if(phase!=2 || consume || memcmp(body+4*(k+2),pc,sizeof pc))return false;
                phase=3;
            }else if(op==0xc0097600 && word(body,k+1)==0x241){
                if(phase!=2 || !consume || word(body,k+9) || word(body,k+10))return false;
                uint32_t pitch=0;
                for(unsigned a=0;a<3;a++){
                    if(word(body,k+2+a)!=((region&(1u<<a))?s.grid[a]/s.local[a]:0) ||
                       word(body,k+6+a)!=s.grid[a])return false;
                    pitch|=(s.local[a]-1)<<(10*a);
                }
                if(word(body,k+5)!=pitch)return false;
                phase=3;
            }else if(op==0xc0031502){
                if(consume || phase!=3 || word(body,k+1)!=1 || word(body,k+2)!=1 ||
                   word(body,k+3)!=1 || word(body,k+4)!=0xa045)return false;
                phase=6;
            }else if(op==0xc0036300){
                // Both the shader grid and the dispatch must see the same
                // 12 bytes. GFX uses SET_BASE and MEC supplies the VA inline.
                if(!consume || phase!=3 || address(body,k+1)!=argument ||
                   word(body,k+3)!=0x24a || word(body,k+4)!=3)return false;
                phase=4;
            }else if(op==0xc0021102){
                if(!graphics || phase!=4 || word(body,k+1)!=1 || address(body,k+2)!=argument)return false;
                phase=5;
            }else if(op==0xc0011602){
                if(!graphics || phase!=5 || word(body,k+1) || (word(body,k+2)&~0x8000u)!=0x2045)return false;
                phase=6;
            }else if(op==0xc0021602){
                if(graphics || phase!=4 || address(body,k+1)!=argument || (word(body,k+3)&~0x8000u)!=0x2045)return false;
                phase=6;
            }else if(op==0xc0055000){
                if(phase!=6 || word(body,k+1)!=0x60200000)return false;
                auto prefetch=address(body,k+2);
                const auto &shader=consume?edgepackets::programs[edgepackets::programIndex[start+bindings]]:generator;
                if((prefetch&mask)!=addressOfCode || prefetch!=address(body,k+4) ||
                   word(body,k+6)!=(0x80000000u|shader.bytes))return false;
                auto code=v.find(prefetch,shader.bytes);
                if(!code || !sha256(shader,code))return false;
                ++bindings;++region;phase=0;
            }
            k+=n;
        }
        return phase==0 && bindings==(consume?limit-start:1);
    }

    bool check(const Views &v,const phxn_cs_ib pair[2],bool gfx,uint64_t prior){
        if(prior>=12 || !pair)return false;
        graphics=gfx;consume=prior&1;shape=unsigned(prior/2);
        const unsigned start=(graphics==consume)?9:0;
        const auto &h=streams[start+(consume?2:0)];
        const auto &b=streams[start+(consume?3+shape:1)];
        if(pair[0].ib_bytes!=h.bytes || pair[1].ib_bytes!=b.bytes)return false;
        auto head=v.find(pair[0].va_start,h.bytes);
        body=v.find(pair[1].va_start,b.bytes);
        bytes=b.bytes;
        if(!head || !body || !sha256(h,head) || !sha256(b,body))return false;
        if(gfx){
            if(word(head,0)!=0xc0023f00 || word(head,3)!=init.bytes/4)return false;
            const auto *linked=v.find(address(head,1),init.bytes);
            if(!linked || !sha256(init,linked) || word(linked,205)!=0x80)return false;
        }else if(word(head,4)!=0xc0017600 || word(head,5)!=0x20d || word(head,6)!=0x80)return false;
        return resolve(v) && decode(v);
    }
};

// Corrupt only local copies and re-run the semantic checks without relying
// on the outer packet hash. No altered byte reaches the submitting client.
inline unsigned failures(const Views &v,const Plan &ok){
    std::vector<uint8_t> copy(ok.body,ok.body+ok.bytes);
    Plan trial=ok;
    trial.body=copy.data();
    unsigned count=0;
    auto refuse=[&](unsigned wordIndex){
        uint8_t &b=copy.at(4*wordIndex);
        b^=1;
        assert(!trial.decode(v));
        b^=1;
        count++;
    };
    for(unsigned k=0;k<ok.bytes/4;){
        const unsigned op=word(ok.body,k),n=packetWords(op);
        assert(n<=ok.bytes/4-k);
        if(op==0xc0036300 || op==0xc0021102 || op==0xc0011602 || op==0xc0021602 ||
           op==0xc0031502 || op==0xc0055000 || (op==0xc0037600 && word(ok.body,k+1)==0x207) ||
           (op==0xc0017600 && word(ok.body,k+1)==0x20c) ||
           ((op==0xc0067600 || op==0xc0097600) && word(ok.body,k+1)==0x241))
            for(unsigned j=1;j<n;j++)refuse(k+j);
        if(op==0xc0055000){
            // The words of the body still match. Prove the referenced
            // ACO code is independently pinned for every binding.
            const uint64_t at=address(ok.body,k+2)&mask;
            std::vector<uint8_t *> memory(v.mem,v.mem+v.count);
            bool tested=false;
            for(unsigned i=0;i<v.count;i++){
                auto r=v.rows+5*i;
                if(at<r[1] || at-r[1]>=r[2])continue;
                assert(r[2]<=4*1024*1024);
                std::vector<uint8_t> code(v.mem[i],v.mem[i]+r[2]);
                code.at(at-r[1])^=1;
                memory[i]=code.data();
                assert(!trial.decode({v.rows,v.count,memory.data()}));
                ++count;tested=true;
                break;
            }
            assert(tested);
        }
        k+=n;
    }
    assert(trial.decode(v));
    std::vector<uint64_t> rows(v.rows,v.rows+5*v.count);
    Views moved{rows.data(),v.count,v.mem};
    for(unsigned i=0;i<v.count;i++)if(v.mem[i]==target.load()){
        for(unsigned j=0;j<5;j++){
            auto &value=rows[5*i+j];
            const auto saved=value;
            value=j?value^1u:0;
            assert(!trial.resolve(moved));
            value=saved;count++;
        }
        auto &other=rows[(i?0:1)*5+1];
        other=ok.base;
        assert(!trial.resolve(moved));
        count++;
        return count;
    }
    assert(false);return 0;
}
}
