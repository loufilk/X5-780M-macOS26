#include "X5Asan.h"
#include "X5Layout.h"
#include "X5Head.hpp"
#include "X5Lease.hpp"
#include <thread>
#include <atomic>
#include "X5Mode.h"
#include "X5Clock.hpp"
#include "X5Policy.hpp"
#include "phx_panel_timing.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
static unsigned checks;
#define CHECK(x) do { ++checks; if(!(x)){ std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); std::abort(); } } while(0)
static void layout(){
    CHECK(x5_gpu(0x1002,0x1900,0xba,0x1d05,0x5008));
    CHECK(!x5_gpu(0x1002,0x1900,0xc8,0x1d05,0x5008));
    CHECK(!x5_gpu(0x1002,0x1900,0xba,0x1d05,0x5009));
    uint64_t gfx[6]={0x2570000,2048,0x2574000,0x458,8,0x2580001};
    uint64_t cmp[6]={0x2540000,1024,0x2541000,24,8,0x2550000};
    CHECK(!x5_queue(gfx)); gfx[4]=968;
    CHECK(x5_queue(gfx) && x5_queue(cmp));
    for(unsigned i=0;i<6;i++){
        uint64_t old=gfx[i]; gfx[i]=UINT64_MAX;
        CHECK(!x5_queue(gfx)); gfx[i]=old;
    }
    cmp[0]=X5_RING_OFF; CHECK(!x5_queue(cmp));
    uint64_t bytes=0;
    CHECK(x5_pages(4097,8192,&bytes) && bytes==8192);
    CHECK(!x5_pages(4097,5000,&bytes) && !x5_pages(UINT64_MAX,UINT64_MAX,&bytes));
    CHECK(!x5_pages(0,4096,&bytes));
    CHECK(x5_span(4096,8192,8192,4096));
    CHECK(!x5_span(4096,8192,4095,4096) && !x5_span(4096,8192,8192,4097));
    CHECK(!x5_span(UINT64_MAX-4095,4096,UINT64_MAX-4095,4096));
    X5Layout l{}, stale{};
    CHECK(!x5_layout_regs(3,2,4,256*X5_MIB,&l));
    CHECK(!x5_layout_regs(0xffffffff,0xffffffff,0xffffffff,256*X5_MIB,&l));
    CHECK(!x5_layout_regs(0x8000,0x801f,0,256*X5_MIB,&l));
    CHECK(!x5_layout_regs(1,0x20,0xffffff,256*X5_MIB,&l));
    CHECK(!x5_layout_regs(1,11,2,256*X5_MIB,&l));
    CHECK(!x5_layout_regs(1,12,2,191*X5_MIB,&l));
    CHECK(!x5_valid({UINT64_MAX-0xffffff,0x1000000,256*X5_MIB,256*X5_MIB}));
    CHECK(x5_layout_regs(0x8000,0x801f,0x6a0,256*X5_MIB,&stale));
    CHECK(x5_layout_regs(0x8700,0x871f,0x660,256*X5_MIB,&l));
    CHECK(x5_same(l,l) && !x5_same(l,stale));
    CHECK(l.size==512*X5_MIB && l.window==256*X5_MIB);
    for (int c:{5,32}){
        const uint64_t mc=l.mc+(c==5?X5_TMR_OFF:X5_TOC_OFF);
        const uint64_t pa=c==5?l.phys+X5_TMR_OFF:0;
        uint32_t w[6]={uint32_t(mc),uint32_t(mc>>32),c==5?uint32_t(X5_TMR_LEN):0x900u,
                       c==5?2u:0u,uint32_t(pa),uint32_t(pa>>32)};
        CHECK(x5_psp(l,c,w,6) && !x5_psp(stale,c,w,6));
        CHECK(!x5_psp(l,c,w,5) && !x5_psp(l,c,nullptr,6) && !x5_psp(l,0xff,w,6));
        for(unsigned i=0;i<6;i++) for(unsigned b=0;b<32;b++){
            w[i]^=1u<<b; CHECK(!x5_psp(l,c,w,6)); w[i]^=1u<<b;
        }
    }
    CHECK(x5_scanout(2560,1600,10240,256*X5_MIB));
    CHECK(!x5_scanout(2560,1600,10240,15*X5_MIB));
    CHECK(!x5_scanout(2560,1600,12288,256*X5_MIB));
    CHECK(!x5_scanout(2560,1600,UINT64_MAX,UINT64_MAX));
    CHECK(!x5_scanout(2560,0,10240,256*X5_MIB));
}
static void display(){
    CHECK(x5::consistentRate(0xfffffe,58,118,500000000,500000000)==120000);
    CHECK(x5::consistentRate(0,30,60,500000000,500000000)==60000);
    CHECK(!x5::consistentRate(0,30,90,500000000,500000000));
    CHECK(!x5::consistentRate(0,59,118,500000000,500000000));
    CHECK(!x5::consistentRate(0,60,120,0,UINT64_MAX));
    X5Mode native{2560,1600,2560,1600,120}, retina{1280,800,2560,1600,119.88};
    CHECK(x5_mode(native,retina,1) && x5_mode(retina,native,0));
    CHECK(!x5_same_mode(native,retina) && x5_same_mode(native,native));
    for(double hz:{0.,59.94,90.,144.,-1.}){
        retina.hz=hz;
        CHECK(!x5_mode(native,retina,1));
    }
    retina.hz=120; retina.ph=800;
    CHECK(!x5_mode(native,retina,1));
    phx::OtgTimingRegisters a{2719,2688u|(128u<<16),32u<<16,0,1699,1697u|(97u<<16),5u<<16,0,1,0,0};
    phx::PanelTiming t{};
    for(unsigned rate:{60000u,120000u}){
        CHECK(phx::decodePanelTiming(a,a,2560,1600,rate,t));
        CHECK(x5::timing(t.width,t.height,t.hTotal,t.vTotal,rate));
        CHECK(t.pixelClock==(rate==60000?277440000:554880000));
        const auto p=(1000000000000ull+rate/2)/rate;
        uint64_t deadline=9000;
        for(unsigned i=0;i<100000;i++){
            uint64_t at=deadline+(i%811==0?47*p:i*7201ull%p);
            uint64_t tick=x5::phase(deadline,at,p);
            CHECK(tick<=at && at-tick<p && (tick-9000)%p==0);
            auto next=x5::alarmAt(tick,at+1400,p,1500000);
            CHECK(next.fire>at+1400 && next.next>=next.fire && (next.next-9000)%p==0);
            deadline=next.next;
        }
    }
    auto b=a; b.hTotal++;
    CHECK(!phx::decodePanelTiming(a,b,2560,1600,120000,t));
    CHECK(!x5::timing(2560,1600,2720,1700,90000));
    CHECK(x5::phase(15,12,10)==15);
    CHECK(x5::alarmAt(25,34,10,2).fire==35);
    CHECK(!x5::alarmAt(UINT64_MAX-1,UINT64_MAX,10,0).fire);
    CHECK(!x5::alarmAt(1,2,0,0).fire);
}
struct FakePCI {
    uint16_t cmd=0x406,ctl=0x81;
    int failWrite=0, writes=0;
    uint16_t command(){return cmd;}
    uint16_t msi(){return ctl;}
    void command(uint16_t value){if(++writes!=failWrite)cmd=value;}
    void msi(uint16_t value){if(++writes!=failWrite)ctl=value;}
};
static void routing(){
    using R=x5::MsiRoute;
    R route{};
    for(uint16_t cmd:{6,0x406}){
        FakePCI p{cmd};
        CHECK(route.enable(p)==R::On && p.cmd==6 && p.ctl==0x80);
        p.cmd|=0x40;
        CHECK(route.restore(p)==R::Off && p.cmd==(cmd|0x40) && p.ctl==0x81);
    }
    for(int fail:{1,2}){
        FakePCI p{}; p.failWrite=fail;
        CHECK(route.enable(p)==R::Off && p.cmd==0x406 && p.ctl==0x81);
    }
    FakePCI p{}; p.ctl=0xffff;
    CHECK(route.enable(p)==R::Rejected && !p.writes);
    p.ctl=0x80;
    CHECK(route.enable(p)==R::Rejected && !p.writes);
    p.ctl=0x81;
    CHECK(route.enable(p)==R::On);
    p.failWrite=p.writes+2;
    CHECK(route.restore(p)==R::Failed);
    p.cmd=0xffff;
    CHECK(route.restore(p)==R::Failed);
}
static void devices(){
    using namespace x5;
    for(unsigned d=0;d<=0xffff;d++) CHECK(controller(0x1022,d,0x1d05,0x5008)==
        (d==0x15b9||d==0x15ba||d==0x15c0||d==0x15c1));
    CHECK(!controller(0x1022,0x15ba,0x1d05,0x5009));
    Ports p{};
    CHECK(ports(0x10000,0x40,0x2000,0x1000,p) && p.count==8);
    CHECK(!ports(0x10000,0x40,0xffffffff,0x1000,p));
    CHECK(!ports(0x10000,0x40,0x300,0x1001,p));
    CHECK(!ports(0x10000,0x40,0x300,0xffffffe0,p));
    CHECK(!ports(0x107f,0x40,0x300,0x1000,p));
    CHECK(ports(0x1080,0x40,0x300,0x1000,p));
    CHECK(validMsi(0x50)&&!validMsi(0x51)&&!validMsi(0xfc-1)&&!validMsi(0x20));
    Transition q; q.boot(0); CHECK(!q.step(0,false).work);
    q.boot(1); unsigned scans=0;
    for(unsigned t=0;t<45000;t+=2){
        auto plan=q.step(t,false);
        CHECK((plan.work&Transition::Poll) && plan.nextMs==2);
        if(plan.work&Transition::Scan) ++scans;
    }
    CHECK(scans==90);
    CHECK(q.step(45000,false).work&Transition::Switch);
    CHECK(!q.step(45001,true).nextMs && !q.step(60000,false).nextMs);
    q.pause(); CHECK(!q.step(1000,false).work);
    CHECK(q.resume() && !q.resume() && q.delay==3000);
    CHECK(q.step(300,false).work&Transition::Scan);
    PowerEdge e;
    for(int i=0;i<1000;i++){
        CHECK(e.update(true)==PowerEdge::NoChange && e.update(false)==PowerEdge::Sleep);
        CHECK(e.update(false)==PowerEdge::NoChange && e.update(true)==PowerEdge::Wake);
    }
    for(unsigned mode=0;mode<=255;mode++){
        CHECK(sleepType(0x54504c53,2,mode)==(mode==25?4u:1u));
        CHECK(sleepType(0x54504c53,1,mode)==1 && sleepType(0,2,mode)==1);
    }
}
static void regions(){
    X5Layout l{0x8700000000ull,0x660000000ull,512*X5_MIB,256*X5_MIB};
    X5Plan p{};
    for(unsigned a=192;a<=512;a+=16) for(unsigned b=192;b<=512;b+=16){
        l.window=a*X5_MIB; l.size=b*X5_MIB;
        CHECK(x5_plan(l,&p));
        unsigned v=a<b?a:b;
        CHECK((p.second.bytes!=0)==(v>=256));
        CHECK((p.arena.bytes!=0)==(v>=240));
        CHECK(p.arena.bytes<=35*X5_MIB && p.visible<=256*X5_MIB);
        CHECK(x5_disjoint(p.second,p.arena) && x5_disjoint(p.micro,p.arena));
        CHECK(!p.arena.bytes || p.arena.offset+p.arena.bytes<=p.visible-8*X5_MIB);
        if (v==224) CHECK(!p.arena.bytes && !p.micro.bytes);
        if (v==240) CHECK(p.arena.bytes==35*X5_MIB);
    }
    CHECK(!x5_plan(l,nullptr));
    CHECK(x5_video_pool(p,X5_VIDEO_BEGIN,35*X5_MIB));
    CHECK(x5_video_pool(p,X5_VIDEO_BEGIN,32*X5_MIB));
    CHECK(!x5_video_pool(p,X5_VIDEO_BEGIN,19*X5_MIB));
    CHECK(!x5_video_pool(p,X5_VIDEO_BEGIN,X5_VIDEO_MIN-X5_PAGE));
    CHECK(!x5_video_pool(p,X5_VIDEO_BEGIN,36*X5_MIB));
    CHECK(!x5_video_pool(p,X5_VIDEO_BEGIN+4,X5_PAGE));
    CHECK(!x5_video_pool(p,X5_VIDEO_BEGIN,0));
    for(unsigned i=0;i<=1028;i++){
        CHECK(bool(x5_video_write(p,X5_VCN_RING,i))==(i && i<=1024 && i%4==0));
        CHECK(bool(x5_video_write(p,X5_VIDEO_BEGIN+i,4))==(i%4==0));
    }
    for (uint64_t a:{X5_TMR_OFF,X5_RING_OFF,X5_VCN_STACK,X5_EXT_BEGIN,X5_VIDEO_BEGIN-4,~3ull})
        CHECK(!x5_video_write(p,a,4));
    CHECK(!x5_video_write(p,X5_VCN_RING+4092,8));
    CHECK(x5_video_write(p,X5_VCN_RING+4092,4));
    CHECK(!x5_video_write(p,X5_VIDEO_BEGIN+X5_VIDEO_MAX-4,8));
    CHECK(!x5_inside({UINT64_MAX-1,4},UINT64_MAX-1,1));
    uint64_t m=0;
    CHECK(x5_cpu_mapping(l.phys,l.window,p.second,&m) && m==l.phys+X5_EXT_BEGIN);
    CHECK(!x5_cpu_mapping(l.phys,X5_EXT_BEGIN,p.second,&m));
    CHECK(!x5_cpu_mapping(UINT64_MAX-4095,l.window,p.second,&m));
}
static void lease(){
    x5::VideoLease l;
    alignas(8) unsigned a[12]{};
    CHECK(!l.held(nullptr) && !l.claim(nullptr) && !l.claim(reinterpret_cast<char *>(a)+1));
    CHECK(l.claim(a,true) && l.claim(a,true) && !l.claim(a,false));
    CHECK(l.regAllowed(a,0x7e40) && !l.regAllowed(a+1,0x7ead));
    l.release(a+1);
    CHECK(l.held(a,true) && !l.claim(a+1));
    l.revoke();
    CHECK(!l.held(a,true) && !l.regAllowed(a,0x7ead) && l.claim(a+1));
    l.release(a);
    CHECK(l.regAllowed(a+1,0x7ead) && !l.regAllowed(a+1,0x7e40));
    l.release(a+1);
    std::thread t[12]; std::atomic<unsigned> ready{0};
    for(unsigned i=0;i<12;i++) t[i]=std::thread([&,i]{
        ++ready;
        while(ready.load()!=12) std::this_thread::yield();
        a[i]=l.claim(&a[i],i%2);
    });
    for(auto &th:t) th.join();
    unsigned n=0;
    for(unsigned i=0;i<12;i++){
        n+=a[i];
        CHECK(l.held(&a[i],i%2)==bool(a[i]));
    }
    CHECK(n==1);
    l.revoke();
    for(unsigned i=0;i<12;i++) CHECK(!l.held(&a[i],i%2));
}
static void edid(){
    uint8_t buf[256]{};
    auto sum=[](uint8_t *b){
        b[127]=0;
        for(unsigned j=0;j<127;j++) b[127]-=b[j];
    };
    x5::Sink s{};
    CHECK(!s.load(nullptr,0) && !s.block(0) && !s.block(1));
    for(unsigned i=1;i<=6;i++) buf[i]=255;
    buf[18]=1;buf[19]=4;buf[20]=0x80;
    sum(buf);CHECK(!s.load(buf,128));
    uint8_t *d=buf+54;
    d[0]=2;d[1]=58;d[2]=128;d[3]=24;d[4]=0x71;d[5]=56;d[6]=45;d[7]=0x40;
    sum(buf);CHECK(!s.load(buf,128)); // reject missing sync data
    d[8]=88;d[9]=44;d[10]=0x45;d[17]=0x1e;
    sum(buf);
    CHECK(s.load(buf,128) && !s.block(0) && s.block(1)[54]==2 && !s.block(2));
    CHECK(!s.load(buf,129) && !s.block(1));
    for(unsigned i=0;i<128;i++){
        buf[i]^=2;CHECK(!s.load(buf,128));buf[i]^=2;
    }
    d[17]=128;sum(buf);CHECK(!s.load(buf,128));
    buf[126]=1;sum(buf);
    uint8_t *c=buf+128;
    c[0]=2;c[1]=3;c[2]=6;c[4]=0x41;c[5]=0x90;sum(c);
    CHECK(s.load(buf,256) && s.block(2)[5]==0x90 && !s.block(UINT32_MAX));
    c[4]=0x42;sum(c);CHECK(!s.load(buf,256) && !s.block(1));
    for(unsigned i=0;i<256;i++){
        c[2]=uint8_t(i);sum(c);
        if (i<7 || i>127) CHECK(!s.load(buf,256));
    }
}
static void head(){
    edid();
    constexpr uint64_t mc=0x8700000000ull+X5_EXT_BEGIN;
    static uint32_t mm[0x34c0+0x21b2+1]{};
    auto *r=mm+0x34c0;
    r[0x6e7]=r[0x702]=mc>>32; r[0x6e6]=r[0x701]=uint32_t(mc);
    r[0x1bc1]=1; r[0x1baa]=2199; r[0x1baf]=1124;
    r[0x1bab]=2100|(180<<16); r[0x1bb6]=1110|(30<<16);
    r[0x6c1]=8; r[0x6e3]=1919; r[0x21b2]=0x101; r[0x218b]=0x1000001;
    x5::Head a{},b{};
    CHECK(!x5::snapshot(nullptr,sizeof(mm),a) && !x5::snapshot(mm,sizeof(mm)-1,a));
    r[0x1bcc]=0xfffffe; CHECK(x5::snapshot(mm,sizeof(mm),a));
    r[0x1bcc]=28; CHECK(x5::snapshot(mm,sizeof(mm),b));
    CHECK(x5::adopt(a,b,mc,500000000));
    CHECK(!x5::adopt(a,a,mc,500000000) && !x5::adopt(a,b,mc,0));
    CHECK(!x5::adopt(a,b,mc+4096,500000000) && !x5::adopt(a,b,mc,1000000000));
    for(unsigned reg:{0x6e7,0x702,0x6e6,0x701,0x1bc1,0x1baa,0x1baf,0x1bab,0x1bb6,
                      0x6c1,0x6e3,0x21b2,0x218b,0x6cf,0x6c3,0x6f6}){
        auto save=r[reg];r[reg]=UINT32_MAX;
        CHECK(!x5::snapshot(mm,sizeof(mm),b) || !x5::adopt(a,b,mc,500000000));
        r[reg]=save;
    }
    uint32_t pitch=0;
    CHECK(x5::pitchValue(0x80000000,10240,2560,pitch) && pitch==(0x80000000u|2559));
    CHECK(!x5::pitchValue(0,7680,2560,pitch) && !x5::pitchValue(0,7684,1920,pitch));
    CHECK(!x5::pitchValue(UINT32_MAX,7680,1920,pitch));
}
int main(){
    if(!x5_test_boundary())return 9;
    regions(); lease(); head();
    layout(); display(); routing(); devices();
    std::printf("X5 native host checks passed: %u (synthetic, no hardware)\n",checks);
}
