// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Adapted from luuumi-dev/nullarc PR 32 (c4c15436) and PR 34 (329b6682).
#pragma once
#include <stdint.h>
namespace x5 {
static constexpr uint32_t computeAcquire[] = {
    0xc0065800u,0,0xffffffffu,0x00ffffffu,0,0,0xau,0xc3b1u
};
static constexpr uint32_t acquireWords=sizeof(computeAcquire)/sizeof(*computeAcquire);
static_assert(acquireWords==8,"ACQUIRE_MEM packet size");
static inline bool submissionWords(uint32_t n,bool gfx,uint32_t capacity,uint32_t &words){
    const uint64_t needed=uint64_t(n)*4+8+(gfx?0:acquireWords);
    if(!n || needed+16>capacity) return false;
    words=uint32_t(needed);
    return true;
}
static inline bool ringRoom(uint64_t next,uint64_t done,uint32_t need,uint32_t capacity){
    return capacity>=16 && need<=capacity-16 && next>=done &&
        next-done<=capacity-16-need && next<=~uint64_t(0)-need;
}
static inline bool mayVerify(unsigned checks,unsigned waits){
    return checks<3 && waits<3600;
}
static inline bool scanoutReady(uint64_t physical,uint64_t offset,uint64_t bytes,uint64_t mapped){
    return physical && offset==0 && bytes>=4 && !(bytes&3u) &&
        bytes<=mapped && bytes<=16ull*1024*1024 && physical<=~uint64_t(0)-bytes;
}
static inline bool samplesAgree(unsigned matches,unsigned samples,unsigned nonzero){
    return samples && matches==samples && nonzero && nonzero<=samples;
}
}
