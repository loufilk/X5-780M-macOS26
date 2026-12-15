#include "X5Queues.hpp"
#include "X5Cache.h"
#include "X5Recycle.hpp"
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
struct Scratch {
    unsigned writes=0,reads=0;
    bool dirty=false;
    int writeVramDwords(uint64_t off,const uint32_t *p,unsigned count){
        assert(off==X5_VIDEO_BEGIN+1024ull*writes++ && count==256);
        for(unsigned i=0;i<count;i++)assert(!p[i]);
        return 0;
    }
    int flushHdp(){return 0;}
    int readVramDwords(uint64_t off,uint32_t *p,unsigned count){
        assert(off==X5_VIDEO_BEGIN+1024ull*reads++);
        for(unsigned i=0;i<count;i++)p[i]=dirty?1:0;
        return 0;
    }
};
static void media(){
    Scratch s;X5Region pool{X5_VIDEO_BEGIN,X5_VIDEO_MIN};
    assert(!recycle(s,pool,[]{return false;}) && !s.writes);
    assert(!recycle(s,{X5_VIDEO_BEGIN-4,X5_VIDEO_MIN},[]{return true;}) && !s.writes);
    assert(recycle(s,pool,[]{return true;}) && s.writes==32768 && s.reads==s.writes);
    s={};s.dirty=true;
    assert(!recycle(s,pool,[]{return true;}) && s.reads==1);
    s={};unsigned n=0;
    assert(!recycle(s,pool,[&]{return ++n<3;}) && s.writes==1024 && !s.reads);
    assert(encodeShape(1920,1080,600,60,false,false));
    assert(!encodeShape(1920,1080,1,60,true,false));
    assert(encodeShape(3840,2160,1,120,true,true));
    assert(!encodeShape(1921,1080,1,60,false,false) && !encodeShape(1920,1080,601,60,false,false));
}
int main(){
    media();
    resume();
    assert(!x5_shader_cost(SIZE_MAX,1) && !x5_shader_cost(1,SIZE_MAX));
    assert(!x5_shader_cost(1,0) && !x5_shader_cost(0,1));
    for(unsigned i=1;i<X5_SHADER_ITEM_LIMIT-20;i+=23){
        assert(x5_shader_cost(i,X5_SHADER_ITEM_LIMIT-20-i)==X5_SHADER_ITEM_LIMIT);
        assert(!x5_shader_cost(i,X5_SHADER_ITEM_LIMIT-19-i));
    }
    std::puts("X5 portable regression passed");
}
