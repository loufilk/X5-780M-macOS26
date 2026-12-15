#include "X5Queues.hpp"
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
    std::puts("X5 portable regression passed");
}
