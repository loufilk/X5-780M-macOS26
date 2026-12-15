// Budget model adapted from nullarc #17 for a 32 GiB X5.
#pragma once
#include <stdint.h>
namespace x5 {
constexpr uint64_t MiB50=1ull<<20;
struct Memory {
    uint64_t used;
    static constexpr uint64_t cap=6144*MiB50;
    uint64_t left(uint64_t pool) const {
        uint64_t remaining=cap-__atomic_load_n(&used,__ATOMIC_RELAXED);
        return pool<remaining?pool:remaining;
    }
    bool reserve(uint64_t n) {
        uint64_t old=__atomic_load_n(&used,__ATOMIC_RELAXED);
        do { if(!n || n>cap-old)return false; }
        while(!__atomic_compare_exchange_n(&used,&old,old+n,false,__ATOMIC_RELAXED,__ATOMIC_RELAXED));
        return true;
    }
    bool release(uint64_t n) {
        uint64_t old=__atomic_load_n(&used,__ATOMIC_RELAXED);
        do { if(!n || n>old)return false; }
        while(!__atomic_compare_exchange_n(&used,&old,old-n,false,__ATOMIC_RELAXED,__ATOMIC_RELAXED));
        return true;
    }
};
struct Reservation {
    Memory &pool;
    uint64_t bytes;
    Reservation(Memory &p,uint64_t n):pool(p),bytes(p.reserve(n)?n:0){}
    Reservation(const Reservation&)=delete;
    void commit(){bytes=0;}
    ~Reservation(){if(bytes)pool.release(bytes);}
};
}
