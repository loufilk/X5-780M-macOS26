#pragma once
#include "X5Queues.hpp"
#include "X5Regions.h"
#include "X5Firmware.hpp"
namespace x5 {
// Transactional replay against a caller-supplied staging backend. There is no
// implicit hardware backend. Commit only after all firmware acks and both
// queues have passed their probes in the same generation.
template<class Backend>
bool replay(const X5Layout &before,const X5Layout &after,Queues &q,uint64_t generation,
            const x5fw::FwLoad *plan,unsigned n,Backend &io){
    constexpr unsigned order[]={2,1,4,71,72,33,34,81,82,68,69,20,21,26,48,25,8};
    if(!x5_same(before,after) || !generation || !q.current(generation) || q.bits() ||
       !plan || n!=sizeof(order)/sizeof(*order))return false;
    for(unsigned i=0;i<n;i++){
        const auto &v=plan[i];
        if(v.fw_type!=order[i] || unsigned(v.file)>=x5fw::kFwFileCount ||
           !v.size || v.size>16*X5_MIB || v.dst>16*X5_MIB-v.size ||
           v.offset<256 || (v.dst|v.offset|v.size)&3)return false;
        for(unsigned j=0;j<i;j++)
            if(!x5_disjoint({v.dst,v.size},{plan[j].dst,plan[j].size}))return false;
    }
    if(!io.begin(generation))return false;
    auto abort=[&]{io.abort();return false;};
    auto current=[&]{return q.current(generation) && !q.bits();};
    for(unsigned i=0;i<n;i++){
        if(!current() || !io.stage(plan[i]) || !current() || !io.ack(i,generation))return abort();
    }
    for(unsigned queue=0;queue<2;queue++)
        if(!current() || !io.probe(queue))return abort();
    if(!current() || !io.commit() || !current())return abort();
    // Caller serializes queue transitions across commit, as in Queues.
    return q.accept(0) && q.accept(1);
}
}
