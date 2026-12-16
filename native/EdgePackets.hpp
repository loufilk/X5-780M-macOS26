// SPDX-License-Identifier: MIT
#pragma once
// These digests describe only the deterministic X5 Mesa fixture. Never
// compare real kernel addresses to test addresses or export the raw buffers.
#include "Transfer.hpp"
#include "X5Edge.h"
namespace edgepackets {
using namespace x5transfer;
constexpr Pin pinned[]={
    {"pinned 0",224,"7a527164abaf9c67ca798455dc61dca9aefee380aab4fa27e78d51f8ecae98f5"},
    {"pinned 1",3264,"d7c5f288218dea8f9a689035a184225c3a23302151ec4b7129110908a839f4d5"},
    {"pinned 2",1984,"77b9b6821ced2ae38735e2af9c0296b18e8b3c088884f02963a4d5bf1d3bc80f"},
    {"pinned 3",288,"4fa2b3edf8330021918b51edb0f1652dfada0e479de630b17ab70a54c9631dfc"},
    {"pinned 4",864,"8a1421a75b59b531b5b9441945e2fc64e5d48efc45ee85d0b0df1f12fba5f9bc"},
    {"pinned 5",1312,"b3f7cf375df4b9660e47229624f66c269c099ff88a4f069e84dd854ae6d08d12"},
    {"pinned 6",2048,"c0e4275667d20f2b80782e27e6c389d42650eddea590a27ace8fc95335959942"},
    {"pinned 7",224,"de416bba4d2dc45b94cb980ab52ff8b12d3b6452a9084aead391c5247b21c2ad"},
    {"pinned 8",3264,"28abd433211f2916dce2530e76ed3b801db7a4eba7ce46563c809f76152d3949"},
    {"pinned 9",1984,"5044dedf242b8596b0282e829709afcec78dde3c5e9550a88415f92818544ec1"},
    {"pinned 10",288,"4978ff6820be5e36c61118eacb5e6223535e1ac98bba918f3c27d4b8589bb1a7"},
    {"pinned 11",864,"486237c6fa1b839bc066992f31fbe27faee6850ea9c0f86ae0faba32c33ab1a8"},
    {"pinned 12",1312,"959d88f3650386274b2dd2faabcea22dd7911534e6c9cf05b3b3e19cb2fe2159"},
    {"pinned 13",2048,"18f6a009d8c4a6a6d56774830431c1eefe55ffcc2a60b80729ddc23626221a47"},
};

constexpr Pin programs[]={
    {"programs 0",832,"fc954d73979938254dca50a73202545d3e7e270c77904a6173ec0ed545e5cba5"},
    {"programs 1",832,"126fc2cb7d0169b5003eaf99a475c7277e9a62c8a7ed526ccba6638131430a30"},
    {"programs 2",800,"b39037d41b62f8fb7f7419e7e5c41643bdc17294ecaab56198411deee4411e40"},
    {"programs 3",800,"527e78a2639d8b64d1ad15ffbee0b3f1c4eac4bfc513c407a37ec43a433cb112"},
    {"programs 4",800,"687da2234e4ac00bf349049d670552ae0122430aa666ee84ac0226d6cd1c0786"},
    {"programs 5",800,"3cab7cd56b85aa865288c13a180eb2e7a919e4b723ec1f38a75063d8cd9fa8af"},
    {"programs 6",768,"e5f1edce92756e318f653f3b3e6181b9f4e2ec8ac923ca344fdb0b42dce72dc0"},
    {"programs 7",768,"07e71aaf87f61c564dd0b5b8cb25c6a09b3e6c1976e86d389c6dd7567e107bf8"},
    {"programs 8",832,"2dc9378442942583341191962b2ad871ff7e62363b8ba9ce0d30cfb5942a7d3a"},
    {"programs 9",832,"6fcf6f5a7cfea4b725d13e62f10590b046c6edff311e50d7cf456b1232cd4723"},
    {"programs 10",832,"b01b9550e0e6f5d93e8224be00fe01acb7a02225c541f9427b4c96bf8867e2f6"},
    {"programs 11",832,"669f248fd722ceb6990444d2bae43970f04dff2000fda894a15854c0fdd68177"},
    {"programs 12",800,"d02d88085e0ff18d3f6714102a391a3cfb154034cffcc7bd9416933c2eea203d"},
    {"programs 13",800,"ce7b6013d85f00d5906cfa22df8cd016af1af2f6dba92e23e0bed54ac09a09db"},
    {"programs 14",800,"ec72257dc12fdcf4f3a7c86a906acc1af4a7084b98e016e1fe6d1ea9bea73803"},
    {"programs 15",800,"18cd246cf852da2b4f3b81cd1d851895caafc2a70438b80a62ce8fedb1e0c2ad"},
    {"programs 16",768,"7b6694a138354794631301b23157d2777ee9cf7771b9507aec4e8ee577e89ce5"},
    {"programs 17",832,"06c570bde438ee3621df0a0b1e278d0432d02b52133599599f0b1e26c0295be7"},
    {"programs 18",832,"bdb0825a7325b21014f69877343d458b277352ca33e3719d5b4b7900eb826c79"},
    {"programs 19",800,"affad6668617b67795a4be541d59f7662d11eacb4abc03ace8f6781808e24315"},
    {"programs 20",800,"d79f7e3af67d8152f415b9c823adaa34135840819c9a70ac41489f4767c87b2f"},
};
constexpr unsigned programIndex[]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,17,18,17,18,19,20};
constexpr unsigned programStart[]={0,8,16,17,18,20,24};
struct Work {
    const uint8_t *head=nullptr,*body=nullptr;
    uint32_t bytes=0;
    unsigned launches=0,positions=0,codeCount=0;
    bool programsMatch(const Views &v,unsigned which){
        if(!body || which>=X5_EDGE_N || !bytes || bytes%4 || bytes>3264)return false;
        unsigned item=programStart[which],limit=programStart[which+1];
        codeCount=0;
        uint64_t program=0;
        bool dispatched=false;
        for(unsigned k=0;k<bytes/4;){
            uint32_t op=word(body,k);
            unsigned length=op==0x80000000?1:2+((op>>16)&0x3fff);
            if((op>>30)<2 || length>bytes/4-k)return false;
            if(op==0xc0017600 && word(body,k+1)==0x20c){
                if(program || item==limit)return false;
                // High bits are checked against the per-engine preamble.
                program=(UINT64_C(0x80)<<40)|(uint64_t(word(body,k+2))<<8);
                dispatched=false;
            }else if(op==0xc0031502 && program){
                if(dispatched)return false;
                dispatched=true;
            }else if(op==0xc0055000){
                if(!program || !dispatched || item>=limit || word(body,k+1)!=0x60200000)return false;
                const Pin &pin=programs[programIndex[item]];
                uint64_t prefetch=address(body,k+2);
                if((prefetch&mask)!=program || prefetch!=address(body,k+4) ||
                   word(body,k+6)!=(0x80000000u|pin.bytes))return false;
                auto code=v.find(prefetch,pin.bytes);
                if(!code || !sha256(pin,code))return false;
                program=0;++item;++codeCount;
            }
            k+=length;
        }
        return !program && item==limit;
    }
    // Interpret just the register sequence emitted by this reviewed fixture.
    // Verify workgroup extents, nominal pitch and unique 3D coverage separately
    // from the packet digest; no shader is executed.
    bool coverage(unsigned which){
        if(!body || which>=X5_EDGE_N || !bytes || bytes%4 || bytes>3264)return false;
        launches=positions=0;
        uint8_t seen[32*18*10]={};
        const auto &s=x5_edge_shapes[which];
        const unsigned expected[X5_EDGE_N]={27,12,1,8,12,18};
        const unsigned n=bytes/4;
        uint32_t local[3]={},first[3]={},count[3]={};
        unsigned phase=0;
        for(unsigned k=0;k<n;){
            uint32_t op=word(body,k);
            unsigned length=op==0x80000000?1:2+((op>>16)&0x3fff);
            if((op>>30)<2 || length>n-k)return false;
            if(op==0xc0037600 && word(body,k+1)==0x207){
                if(phase)return false;
                for(unsigned i=0;i<3;i++)local[i]=word(body,k+2+i);
            }else if(op==0xc0097600 && word(body,k+1)==0x241){
                if(phase || word(body,k+9) || word(body,k+10))return false;
                uint32_t packed=0;
                for(unsigned i=0;i<3;i++){
                    if(word(body,k+6+i)!=s.grid[i])return false;
                    first[i]=word(body,k+2+i);
                    packed|=(s.local[i]-1)<<(10*i);
                }
                if(word(body,k+5)!=packed)return false;
                phase=1;
            }else if(op==0xc0037600 && word(body,k+1)==0x24a){
                if(phase!=1)return false;
                for(unsigned i=0;i<3;i++)count[i]=word(body,k+2+i);
                phase=2;
            }else if(op==0xc0031502){
                if(phase!=2 || (word(body,k+4)&~0x8000u)!=0x2045)return false;
                uint32_t start[3],end[3];
                for(unsigned i=0;i<3;i++){
                    if(!count[i] || count[i]>2 || count[i]!=word(body,k+1+i) ||
                       first[i]>(s.grid[i]-1)/s.local[i])return false;
                    start[i]=first[i]*s.local[i];
                    unsigned remain=s.grid[i]-start[i];
                    if(local[i]!=(s.local[i]<remain?s.local[i]:remain))return false;
                    end[i]=start[i]+count[i]*local[i];
                    if(end[i]>s.grid[i])return false;
                }
                for(unsigned z=start[2];z<end[2];++z)
                for(unsigned y=start[1];y<end[1];++y)
                for(unsigned x=start[0];x<end[0];++x){
                    if(seen[x+32*(y+18*z)]++)return false;
                    ++positions;
                }
                phase=0;++launches;
            }else if(phase)return false;
            k+=length;
        }
        return !phase && launches==expected[which] && positions==s.grid[0]*s.grid[1]*s.grid[2];
    }
    bool check(const Views &v,const phxn_cs_ib pair[2],bool gfx,uint64_t sequence){
        if(!pair || sequence>=6)return false;
        unsigned base=gfx?0:7;
        const auto &h=pinned[base], &b=pinned[base+1+sequence];
        if(pair[0].ib_bytes!=h.bytes || pair[1].ib_bytes!=b.bytes)return false;
        head=v.find(pair[0].va_start,h.bytes);
        body=v.find(pair[1].va_start,b.bytes);
        if(!head || !body || !sha256(h,head) || !sha256(b,body))return false;
        if(gfx){
            if(word(head,0)!=0xc0023f00 || word(head,3)!=init.bytes/4)return false;
            auto linked=v.find(address(head,1),init.bytes);
            if(!linked || !sha256(init,linked) || word(linked,205)!=0x80)return false;
        }else if(word(head,4)!=0xc0017600 || word(head,5)!=0x20d || word(head,6)!=0x80)return false;
        bytes=b.bytes;
        return coverage(unsigned(sequence)) && programsMatch(v,unsigned(sequence));
    }
};
}
