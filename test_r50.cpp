#include "X5Asan.h"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <thread>
#include <atomic>
#include "X5Memory.hpp"
#include "X5Retire.hpp"
int main(){
    if(!x5_test_boundary())return 9;
    {
        x5::Memory pool{};
        assert(!pool.reserve(UINT64_MAX) && !pool.release(1));
        { x5::Reservation hold(pool,pool.cap);assert(hold.bytes && !pool.left(1) && !pool.reserve(1)); }
        assert(pool.used==0);
        std::thread jobs[8];
        for(auto &job:jobs)job=std::thread([&]{for(unsigned i=0;i<10000;i++){
            x5::Reservation r(pool,pool.cap/4);
            if(r.bytes && i%2){r.commit();assert(pool.release(pool.cap/4));}
        }});
        for(auto &job:jobs)job.join();
        assert(pool.used==0 && pool.left(123)==123);
    }
    {
        uint64_t done=1;bool healthy=true;int polls=0;
        auto wait=[&](uint64_t ticket){return x5::waitRetired(ticket,[&]{return healthy;},
            [&]{return done;},[&]{++done;return ++polls<5;});};
        assert(wait(1) && !polls);
        assert(wait(6) && polls==5);
        assert(!wait(9) && polls==6);
        healthy=false;assert(!wait(0) && !wait(6));
        assert(!x5::waitRetired(3,[&]{return true;},[]{return 2;},[]{return false;}));
    }
    return 0;
}
