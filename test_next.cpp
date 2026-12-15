#include "X5Asan.h"
#include "X5Recovery.hpp"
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
#include <initializer_list>
#include "X5Ddc.hpp"
#include <cstring>
struct EdidBus{
    unsigned calls=0;
    bool change=false;
    uint8_t edid[256]{};
    bool block(unsigned n,uint8_t *to){
        if(n>1)return false;
        ++calls;std::memcpy(to,edid+128*n,128);
        if(change && calls==3){++to[20];--to[127];}
        return true;
    }
    void seal(){
        for(unsigned offset:{0u,128u}){
            edid[offset+127]=0;
            for(unsigned i=offset;i<offset+127;i++)edid[offset+127]-=edid[i];
        }
    }
};
#include "X5Link.hpp"
static void monitors(){
    assert(!tmds(582000,600000,false).accepted && tmds(582000,600000,true).scdc==3);
    assert(!tmds(582000,340000,true).accepted && tmds(148500,340000,false).accepted);
    assert(displayPort(582000,4,5400).lanes==4 && !displayPort(582000,2,5400).accepted);
    Train t;
    assert(t.next(true,true,false,false,false)==Train::Clock);
    assert(t.next(true,true,true,false,false)==Train::Equalize);
    assert(t.next(true,true,true,true,true)==Train::Up);
    assert(t.next(true,true,false,true,true)==Train::Failed);
    assert(t.next(false,true,true,true,true)==Train::Down);
    for(unsigned i=0;i<6;i++)t.next(true,true,false,false,false);
    assert(t.phase==Train::Failed);
    for(unsigned hz:{60u,90u,120u,144u}){
        EdidBus bus;
        auto *p=bus.edid;
        for(unsigned i=1;i<7;i++)p[i]=255;
        p[18]=1;p[19]=4;p[20]=128;p[126]=1;
        p[128]=2;p[129]=3;p[130]=4;
        const uint8_t desc[]={0,0,0x80,0x18,0x71,0x38,45,0x40,88,44,0x45,0,0,0,0,0,0,0x1e};
        std::memcpy(p+132,desc,18);
        unsigned clock=2200u*1125*hz/10000;
        p[132]=clock&255;p[133]=clock>>8;bus.seal();
        Sink sink{};
        assert(readSink(bus,sink) && sink.used==1 && sink.timings[0].mHz==hz*1000);
        Head a{};a.totalH=2199;a.totalV=1124;a.pitch=1919;a.config=8;a.control=1;
        a.blankH=1999+(79<<16);a.blankV=1100+(20<<16);
        a.encoder=0x101;a.source=0x1000001;a.inUse=a.primary=4096;a.count=0xffffff;
        Head b=a;b.count=hz/2-1;
        assert(sink.observed(a,b,4096,500000000).mHz==hz*1000);
        b.count+=4;assert(!sink.observed(a,b,4096,500000000).flag);
        bus.calls=0;bus.change=true;assert(!readSink(bus,sink) && !sink.count);
        bus.change=false;p[149]|=128;bus.seal();assert(!readSink(bus,sink));
    }
}
#include "X5Power.h"
static void power(){
    for(int n=0;n<=10000;n++){
        auto p=x5_power(n,10000,0,0,48,50,2,1);
        assert(p.percent==(n+50)/100 && p.minutes==48 && p.low==(n<=1000));
    }
    assert(x5_power(1,0,1,1,-1,12,0,0).percent==-1);
    assert(x5_power(10,9,0,1,2,5,0,0).charging==-1);
    assert(x5_power(1,9,1,0,2,5,0,0).minutes==-1);
    assert(x5_power(1,9,1,1,2,5,0,0).minutes==5);
    SleepDecision d;
    for(unsigned i=0;i<10000;i++){
        d.record(4,25);assert(d.consume() && !d.consume());
        d.record(4,25);d.reset();assert(!d.consume());
        d.record(4,25);d.record(1,25);assert(!d.consume());
        d.record(4,3);assert(!d.consume());
    }
}
#include "X5Policy.hpp"
static void usb(){
    const uint16_t ids[]={0x15b9,0x15ba,0x15c0,0x15c1,0xffff};
    for(auto a:ids)for(auto b:ids)for(auto c:ids)for(auto d:ids){
        Controllers v{};
        for(auto id:{a,b,c,d})v.add(id);
        const bool match=a!=65535 && b!=65535 && c!=65535 && d!=65535 &&
            a!=b && a!=c && a!=d && b!=c && b!=d && c!=d;
        assert(v.complete()==match);v.add(a);assert(!v.complete());
    }
}
#include "X5Metal.h"
#include "X5Descriptors.h"
static void descriptors(){
    constexpr uint32_t deco=(4u<<16)|71;
    uint32_t m[]={0x07230203u,0x10000,0,5,0,
        deco,1,33,0, deco,1,34,3, deco,2,34,2, deco,2,33,2,
        deco,3,33,640, deco,4,33,127};
    uint64_t bits[4];
    auto mask=[&](int split,size_t size){return x5_descriptor_mask(m,size,bits,split,192,640,480,128);};
    assert(mask(1,sizeof m) && bits[0]==0 && bits[1]==(1ull<<63) && bits[2]==0 && bits[3]==1);
    assert(mask(0,sizeof m) && bits[0]==1);
    for(size_t i=0;i<sizeof m;i++)if(i<20 || (i-20)%16)assert(!mask(1,i));
    m[6]=5;assert(!mask(1,sizeof m) && !bits[0] && !bits[3]);m[6]=1;
    m[5]=0;assert(!mask(1,sizeof m));m[5]=deco;
    m[12]=4;assert(!mask(1,sizeof m));m[12]=3;
    for(unsigned v=0;v<1024;v++){
        m[28]=v;
        assert(mask(1,sizeof m)==int(v<192 || (v>=480 && v<608) || v==640));
    }
}
#include <initializer_list>
#include "X5Surface.h"
#include "X5Phoenix.hpp"
static void phoenix(){
    uint32_t words=0;
    for(unsigned i=1;i<=1024;i++)for(bool gfx:{true,false}){
        unsigned ideal=i*4+(gfx?8:16);
        assert(submissionWords(i,gfx,ideal+16,words) && words==ideal);
        assert(!submissionWords(i,gfx,ideal+15,words));
        assert(ringRoom(100,100,ideal,ideal+16) && !ringRoom(101,100,ideal,ideal+16));
    }
    assert(!submissionWords(UINT32_MAX,false,UINT32_MAX,words));
    assert(!submissionWords(0,true,1024,words) && !ringRoom(UINT64_MAX,UINT64_MAX,8,100));
    assert(!ringRoom(9,10,1,64) && !ringRoom(0,0,64,16));
    assert(mayVerify(0,3599) && !mayVerify(0,3600) && !mayVerify(3,0));
    assert(scanoutReady(4096,0,16384000,16384000) && !scanoutReady(0,0,4096,4096));
    assert(!scanoutReady(4096,1,4096,4096) && !scanoutReady(UINT64_MAX,0,4096,4096));
    assert(!scanoutReady(4096,0,4096,4095) && !scanoutReady(4096,0,16777220,16777220));
    assert(samplesAgree(4,4,1) && !samplesAgree(3,4,4) && !samplesAgree(4,4,0));
}
int main(){
    phoenix();
    uint64_t key=0;
    assert(x5_surface_number(UINT32_MAX,255,&key) && key==0xffffffffffull);
    assert(!x5_surface_number(0,256,&key) && !x5_surface_number(1,UINT64_MAX,&key));
    assert(x5_publication_ms(nullptr)==8 && x5_publication_ms("1")==1 && x5_publication_ms("16")==16);
    for(auto str:{"0","-1","17","16 ","2000","x",""})assert(x5_publication_ms(str)==8);
    descriptors();
    assert(x5_table_fits(31,1) && !x5_table_fits(31,SIZE_MAX/8) && !x5_table_fits(SIZE_MAX,1));
    uint64_t address=0;
    assert(x5_slots(0,31,31) && x5_slots(31,0,31) && !x5_slots(SIZE_MAX,1,31));
    assert(!x5_slots(1,SIZE_MAX,31) && !x5_slots(31,1,31));
    assert(x5_buffer_address(0x100,256,255,&address) && address==0x1ff);
    assert(!x5_buffer_address(UINT64_MAX,2,1,&address) && !x5_buffer_address(1,128,128,&address));
    if(!x5_test_boundary())return 9;
    usb();
    power();
    monitors();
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
