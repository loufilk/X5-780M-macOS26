// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
#include "X5Cp.h"
#include "X5Gart.h"
namespace x5 {
// Only the paired 4 x (request, query) MES 11 startup sequence. The queue
// processor may poll the write shadow, so a check at the doorbell is too late.
// Caller serializes with the GPU lock. Reset only at a new lifecycle epoch.
struct Schedule {
    static constexpr uint64_t ring=0x2510000, wb=ring+4096;
    unsigned stage{0},signals{0};
    // Detect drift even if both copies have the same corruption. This is
    // a word-wise consistency check, not authentication. The build pins the
    // original 960 words by SHA-256 in native/mes_inputs.json.
    static bool clearState(const volatile uint32_t *vram){
        if(!vram)return false;
        const auto *a=vram+0x2570000/4,*b=vram+0x2576000/4;
        uint64_t digest=14695981039346656037ull;
        for(unsigned i=0;i<960;++i){
            const uint32_t w=a[i];
            if(w!=b[i])return false;
            digest=(digest^w)*1099511628211ull;
        }
        return digest==0x34730eecc2d13812ull;
    }
    unsigned published{0};
    static bool overlaps(uint64_t off,uint32_t bytes,uint64_t pos,uint64_t len){
        return bytes && off<pos+len && (off>=pos || bytes>pos-off);
    }
    // GFX and MEC may fetch via shadow polling even before notify(). Check
    // the probe payload and its address translation before making it visible.
    bool probeUpload(uint64_t off,const uint32_t *data,uint32_t bytes,uint64_t phys,
                     const volatile uint32_t *vram,unsigned adopted){
        for(unsigned q=0;q<2;q++){
            const uint64_t base=q?0x2570000:0x2540000,shadow=q?0x2574000:0x2541000;
            const uint64_t target=0x2520000+64*q;
            if(published&(1u<<q)){
                if(overlaps(off,bytes,base,q?0x7000:0x4000) ||
                   overlaps(off,bytes,target,4) || overlaps(off,bytes,X5_GART_PT,X5_GART_ENTRIES*8))
                    return false;
                continue;
            }
            if(!overlaps(off,bytes,shadow+16,8))continue;
            if(!vram || !data || q!=adopted)return false;
            if(off==shadow && bytes==128){
                if(signals!=2+2*q || stage!=11+3*q)return false;
                for(unsigned i=0;i<32;i++)if(data[i])return false;
                return true;
            }
            if(off!=shadow+16 || bytes!=8 || data[1] || data[0]!=(q?968u:8u) ||
               signals!=3+2*q || !acknowledged(vram,3+q))return false;
            const uint64_t addr=X5_GART_VA+target,pte=(phys+(target&~4095ull))|0x71;
            const auto *page=vram+(X5_GART_PT+8*(target>>12))/4;
            const uint32_t expected[]={0xc0017900u,0x40u+q,0xdeadbeefu,0xc0033700u,
                0x00100500u,uint32_t(addr),uint32_t(addr>>32),q?0x6f7a6f7au:0xfeedf00du};
            if(vram[shadow/4+4] || vram[shadow/4+5] || vram[target/4] ||
               page[0]!=uint32_t(pte) || page[1]!=uint32_t(pte>>32))return false;
            for(unsigned i=0;i<8;i++)if(vram[base/4+data[0]-8+i]!=expected[i])return false;
            if(q && !clearState(vram))return false;
            published|=1u<<q;
            return true;
        }
        return true;
    }
    // The paired path has exactly six notifications. MES can poll the
    // shadow ahead of the doorbell, so do not require a pending fence here.
    bool notify(uint64_t off,uint64_t value,const volatile uint32_t *vram,unsigned adopted){
        struct Step { unsigned phase,mask,db,shadow,dwords; };
        constexpr Step steps[]={
            { 8,0,0x58,wb+16,128},{11,0,0x58,wb+16,256},{14,0,0x58,wb+16,384},
            {14,0,24,0x2541010,8},{17,1,0x58,wb+16,512},{17,1,X5_CP_GFX_FIRST,0x2574010,968}
        };
        if(!vram || signals>=sizeof(steps)/sizeof(steps[0]))return false;
        const auto &s=steps[signals];
        if((signals==3 && published!=1) || (signals==5 && published!=3))return false;
        if(stage!=s.phase || adopted!=s.mask || off!=s.db ||
           value!=s.dwords)return false;
        __asm__ __volatile__("mfence" ::: "memory");
        if(vram[s.shadow/4]!=value || vram[s.shadow/4+1])return false;
        ++signals;
        return true;
    }
    static bool touches(uint64_t off,uint32_t bytes){
        return bytes && off<ring+8192 && (off>=ring || bytes>ring-off);
    }
    static void put(uint32_t *p,unsigned at,uint64_t value){
        p[at]=uint32_t(value);p[at+1]=uint32_t(value>>32);
    }
    // Offsets in dwords. Match reserved fields as well as active ones.
    static void request(uint32_t (&p)[128],uint64_t mc,unsigned index){
        const uint64_t shadow=mc+wb;
        if(index==0){
            p[0]=0x40001;p[1]=p[2]=X5_MES_USERS;
            for(unsigned i=5;i<9;++i)p[i]=X5_MES_COMPUTE_HQD;
            p[13]=X5_MES_GFX_HQD;p[15]=X5_MES_SDMA_HQD;
            put(p,22,shadow+128);put(p,24,shadow+136);
            p[26]=0x1260;p[27]=0xa000;p[28]=0x2402c00;
            p[34]=0x13200;p[35]=0x1a000;p[36]=0x2408800;
            p[42]=0x10a0;p[43]=0x240a000;
            put(p,50,shadow+64);p[52]=1;p[54]=0x447;
        }else if(index==1){
            p[0]=0x400b1;put(p,2,shadow+64);p[4]=1;
        }else{
            const bool gfx=index==3;
            p[0]=0x40021;p[18]=gfx?X5_CP_GFX_FIRST/4:6;
            put(p,19,mc+(gfx?0x2575000:0x2542000));
            put(p,21,mc+(gfx?0x2574010:0x2541010));
            p[27]=gfx?0:1;p[36]=0x2000;
            put(p,37,shadow+64);p[39]=1;
        }
        p[64]=0x400b1;put(p,66,shadow+32);p[68]=index+1;
    }
    // Do not let the next status clear destroy the previous command's only
    // remaining acknowledgment. Check the full 64-bit shadow, fence and status.
    bool acknowledged(const volatile uint32_t *vram,unsigned count) const {
        if(!vram || count>4 || stage!=5+3*count)return false;
        const auto *w=vram+wb/4;
        auto valid=[&](){
            return w[4]==count*128 && !w[5] && w[8]==count && !w[9] &&
                w[16]==unsigned(count!=0) && !w[17];
        };
        __asm__ __volatile__("mfence" ::: "memory");
        if(!valid())return false;
        __asm__ __volatile__("mfence" ::: "memory");
        return valid();
    }
    bool upload(uint64_t off,const uint32_t *data,uint32_t bytes,uint64_t mc,
                const volatile uint32_t *vram,unsigned adopted){
        if(!data || !vram || !mc || mc>=(1ull<<48) || stage>=17 ||
           adopted!=unsigned(stage>=14))return false;
        if(stage<5){
            if(off!=ring+stage*1024 || bytes!=(stage==4?128u:1024u))return false;
            for(unsigned i=0;i<bytes/4;++i)if(data[i])return false;
        }else{
            const unsigned n=(stage-5)/3, phase=(stage-5)%3;
            const uint64_t at=ring+n*512;
            if(phase==0){
                if(off!=wb+64 || bytes!=16 || data[0] || data[1] || data[2] || data[3] ||
                   signals!=n+(n==3) || !acknowledged(vram,n))return false;
            }else{
                uint32_t expected[128]{};
                request(expected,mc,n);
                if(phase==1){
                    if(off!=at || bytes!=512)return false;
                    for(unsigned i=0;i<128;++i)if(data[i]!=expected[i])return false;
                }else{
                    if(off!=wb+16 || bytes!=8 || data[0]!=(n+1)*128 || data[1])return false;
                    __asm__ __volatile__("mfence" ::: "memory");
                    const auto *w=vram+wb/4;
                    if(w[4]!=n*128 || w[5] || w[8]!=n || w[9] || w[16] || w[17])return false;
                    for(unsigned i=0;i<128;++i)if(vram[at/4+i]!=expected[i])return false;
                }
            }
        }
        ++stage;
        return true;
    }
};
}
