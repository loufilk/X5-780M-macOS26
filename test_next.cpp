#include "X5Queues.hpp"
#include "X5Cache.h"
#include <cassert>
#include <cstdio>
using namespace x5;
static void resume(){
    Queues q;
    for(unsigned round=1;round<=8192;round++){
        auto epoch=q.epoch();
        assert(q.current(epoch) && !q.current(0) && !q.current(epoch-1));
        assert(q.accept(0) && !q.accept(0) && q.accept(1) && q.ready());
        q.sleep(true);
        assert(!q.current(epoch) && !q.current(epoch+1) && !q.ready());
        assert(!q.wake(false) && q.wake(true));
        assert(!q.current(epoch) && q.current(epoch+1));
    }
    q.sleep(false);assert(!q.wake(true) && !q.current(0));
    for(unsigned i=0;i<2000000;i+=11){
        unsigned us=waitUs(1000000,1000000+i);
        assert((us==0)==(i==0) && uint64_t(us)*1000<=i+999);
    }
}
int main(){
    resume();
    assert(!x5_shader_cost(SIZE_MAX,1) && !x5_shader_cost(1,SIZE_MAX));
    assert(!x5_shader_cost(1,0) && !x5_shader_cost(0,1));
    for(unsigned i=1;i<X5_SHADER_ITEM_LIMIT-20;i+=23){
        assert(x5_shader_cost(i,X5_SHADER_ITEM_LIMIT-20-i)==X5_SHADER_ITEM_LIMIT);
        assert(!x5_shader_cost(i,X5_SHADER_ITEM_LIMIT-19-i));
    }
    std::puts("X5 portable regression passed");
}
