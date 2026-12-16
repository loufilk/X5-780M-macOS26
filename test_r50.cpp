#include "X5Asan.h"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <thread>
#include <atomic>
#include "X5Memory.hpp"
#include "X5Retire.hpp"
#include "X5Slots.hpp"
#include "X5Submission.hpp"
#include "X5Wave.h"
#include "X5SurfaceImport.h"
#include "X5Spirv.h"
#include "X5Clock.hpp"
#include "X5Planes.h"
#include "X5Recycle.hpp"
#include "X5TestPattern.h"
#include "X5Audio.h"
#include "X5Network.h"
#include "X5Resume.hpp"
#include "X5Recovery.hpp"
#include "X5Power.h"
#include "X5Head.hpp"
#include "X5Policy.hpp"
#include "X5Readback.h"
#include "X5Vbl.h"
#include "X5Provider.h"
int main(){
    if(!x5_test_boundary())return 9;
    for(unsigned hz=60;hz<=120;hz*=2){
        X5PanelClock fb={42,2560,1600,2720,1700,hz*1000,0};
        X5Vbl d={2000000000ull,2*hz,0,0,0};
        uint64_t rate=0;
        for(unsigned i=0;i<=1082;++i){
            d.ticks=i;
            int want=i>1081?0:(i+1>=2*hz && i<=2*hz+1?1:-1);
            assert(x5_panel_interval(fb,fb,d,&rate)==want);
            if(want)assert(rate==i*500);
        }
        d.ticks=2*hz;
        fb.reported=fb.mhz;
        assert(x5_panel_interval(fb,fb,d,&rate)==1 && rate==fb.mhz);
        for(auto field:{&X5PanelClock::entry,&X5PanelClock::width,&X5PanelClock::height,
                        &X5PanelClock::ht,&X5PanelClock::vt,&X5PanelClock::mhz,&X5PanelClock::reported}){
            auto changed=fb;
            (changed.*field)++;
            assert(!x5_panel_interval(fb,changed,d,&rate));
        }
        fb.reported=1;
        assert(!x5_panel_interval(fb,fb,d,&rate));
        fb.reported=0;
        d.ticks=UINT64_MAX;
        assert(!x5_panel_interval(fb,fb,d,&rate));
        d.ns=UINT64_MAX;d.ticks=1;
        assert(!x5_panel_interval(fb,fb,d,&rate));
    }

    for(unsigned id=0;id<65536;id++){
        assert(x5_port(0x14c3,id)==(id==0x7922?1:0));
        assert(x5_port(0x1f0a,id)==(id==0x6801?2:0));
        assert(x5_port(id,0x7922)==(id==0x14c3?1:0));
        assert(x5_port(id,0x6801)==(id==0x1f0a?2:0));
    }
    for(unsigned a=0;a<3;++a)for(unsigned b=0;b<3;++b)
    for(unsigned bt=0;bt<3;++bt)for(unsigned services=0;services<4;++services){
        X5NetReport wifi={a,0,0,0},copper={b,0,0,0};
        bool ok=a<2 && b<2 && (bt==0 ? !services : bt==1 && services<3);
        assert(x5_net_unambiguous(wifi,copper,bt,services&1,services&2)==ok);
    }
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
        assert(!wait(6) && polls==5);
        assert(wait(6) && polls==5);
        unsigned reads=0;
        assert(!x5::waitRetired(1,[]{return true;},[&]{return reads++;},[]{return false;}));
        assert(reads==1);
        bool live=true;
        assert(!x5::waitRetired(1,[&]{return live;},[&]{live=false;return 1;},[]{return true;}));
        assert(!wait(9) && polls==6);
        healthy=false;assert(!wait(0) && !wait(6));
        assert(!x5::waitRetired(3,[&]{return true;},[]{return 2;},[]{return false;}));
    }
    {
        x5::Slots<4097> slots;
        for(unsigned i=1;i<=4096;i++){assert(slots.firstFree()==i);slots.set(i,true);}
        assert(slots.firstFree()==4097 && slots.next(4095)==4096);
        for(unsigned i=1;i<=4096;i++)if(i%65)slots.set(i,false);
        unsigned n=0;
        for(unsigned i=slots.next(0);i<4097;i=slots.next(i))assert(i==65*++n);
        assert(n==63 && slots.firstFree()==1 && slots.next(UINT32_MAX)==4097);
        x5::Slots<64> small;
        for(unsigned i=0;i<=64;i++)small.set(i,true);
        assert(small.firstFree()==64 && small.next(63)==64);
    }
    {
        uint32_t selected=0;
        assert(x5::sameEngine(0,1,selected) && x5::sameEngine(1,1,selected));
        assert(!x5::sameEngine(2,0,selected) && selected==1 && x5::sameEngine(0,0,selected));
        const uint64_t half=1ull<<47;
        for(uint64_t base:{half,2*half}){
            assert(x5::canonicalSpan(base-4,4) && !x5::canonicalSpan(base-4,8));
        }
        assert(x5::canonicalSpan(half,4096) && !x5::canonicalSpan(0,4096));
    }
    {
        X5Wave wave{32,16,1024,1};uint32_t l[]={16,2,1};
        assert(!x5_wave_size("auto") && !x5_wave_size("32x") && x5_wave_size("64")==64);
        assert(!x5_wave_fit(wave,l,0) && x5_wave_fit(wave,l,1));
        for(unsigned n=0;n<=2048;n++){
            l[0]=n;l[1]=1;
            assert(bool(x5_wave_fit(wave,l,0))==(n && n<=512 && !(n%32)));
        }
        l[0]=32;l[1]=UINT32_MAX;assert(!x5_wave_fit(wave,l,1));
    }
    {
        assert(x5_surface_span(65536,16384000,4096,4096,10240,1600,10240)==16384000);
        assert(!x5_surface_span(65536,16383999,4096,4096,10240,1600,10240));
        assert(!x5_surface_span(65536,4096,65536,4096,128,2,64));
        assert(!x5_surface_span(65536,SIZE_MAX,4096,4096,128,1,128));
        assert(!x5_surface_span(65536,4096,4096,4096,SIZE_MAX-31,SIZE_MAX,128));
        assert(x5_promote_surface(1,1,0) && !x5_promote_surface(2,1,0) && !x5_promote_surface(0,1,1));
    }
    {
        uint32_t w[]={0x07230203,0x10000,0,1,0,1u<<16,2u<<16,0};
        unsigned char bytes[33]={};memcpy(bytes+1,w,32);
        assert(x5_spirv_cacheable(bytes+1,32) && !x5_spirv_cacheable(w,28));
        for(unsigned n=0;n<65536;++n){w[6]=n<<16;assert(bool(x5_spirv_cacheable(w,32))==(n==2));}
        w[6]=2u<<16;w[4]=3;assert(!x5_spirv_cacheable(w,32));
    }
    {
        for(uint64_t p:{8333333u,16666667u}){
            for(unsigned i=1;i<=10000;i++){
                uint64_t now=19+p*i+p/2,tick=x5::phase(19,now,p);
                assert(x5::missed(19,now,p)==i && x5::missed(tick,now+p,p)==1);
                assert(x5::alarmAt(tick,now+p,p,100).next>now+p);
            }
        }
        assert(!x5::missed(0,100,1) && !x5::missed(1,2,0));
    }
    {
        assert(x5_yuv_plane(1920,1080,8,1,960,540,1920));
        assert(x5_yuv_plane(3840,2160,10,0,3840,2160,7680));
        assert(!x5_yuv_plane(3840,2160,10,1,1920,1080,7679));
        assert(!x5_yuv_plane(3840,2160,8,1,1920,1080,SIZE_MAX));
        assert(!x5_yuv_plane(1920,1081,8,0,1920,1081,1920));
    }
    {
        for(unsigned fps=0;fps<=121;++fps){
            assert(x5::encodeShape(3840,2160,600,fps,true,true)==(fps>=1 && fps<=120));
            assert(!x5::encodeShape(3840,2160,600,fps,true,false));
            assert(!x5::encodeShape(1920,1080,601,fps,false,false));
        }
    }
    {
        static uint16_t pixels[360][672];
        assert(x5_pattern(pixels,1344,360,0,1,0));
        assert(pixels[0][0]==8192 && pixels[359][80]==53760 && !pixels[359][640]);
        assert(x5_pattern(pixels,1344,180,1,1,1) && pixels[0][10]==32768);
        assert(!x5_pattern(pixels,1279,360,1,1,0));
    }
    {
        assert(x5_channels(2,40,8,16) && !x5_channels(3,40,8,16) && !x5_channels(UINT32_MAX,0,8,16));
        assert(x5_audio_rate(48000)==48000 && x5_audio_rate(44099.9)==44100 && x5_audio_rate(-1)==0);
    }
    {
        uint8_t a[16]={169,254};assert(x5_address(1,a,4)==1);
        a[0]=10;assert(x5_address(1,a,4)==3 && !x5_address(0,a,4));
        a[0]=0xfe;assert(x5_address(1,a,16)==1);
        a[0]=0x20;assert(x5_address(1,a,16)==5);
    }
    {
        x5::Aperture a{0x10000,0x2000};
        assert(x5::preserved(a,a) && !x5::preserved(a,{a.base+4096,a.length}));
        assert(!x5::preserved(a,{a.base,4096}) && !x5::preserved({UINT64_MAX,1},{UINT64_MAX,1}));
    }
    {
        unsigned mask=0,step=0;
        assert(x5::drain([&]{return step==0?3u:step==1?2u:0u;},[&]{return ++step<=2;},mask));
        assert(step==2 && !mask);
        step=0;
        assert(!x5::drain([&]{return step<2?3u:0u;},[&]{return ++step<2;},mask));
        assert(mask==3 && step==2);
        assert(!x5::drain([]{return 1u;},[]{return false;},mask) && mask==1);
    }
    {
        constexpr unsigned order[]={2,1,4,71,72,33,34,81,82,68,69,20,21,26,48,25,8};
        x5fw::FwLoad plan[17]{};
        for(unsigned i=0;i<17;i++)plan[i]={x5fw::FwFile(0),256,4,order[i],4*i};
        X5Layout layout{1ull<<32,2ull<<32,256ull<<20,256ull<<20};
        struct Device {
            x5::Queues &q;unsigned interrupt,index=0,aborted=0;
            bool event(){if(index++==interrupt)q.sleep(true);return true;}
            bool begin(uint64_t){return event();}
            bool stage(const x5fw::FwLoad&){return event();}
            bool ack(unsigned,uint64_t){return event();}
            bool probe(unsigned){return event();}
            bool commit(){return event();}
            void abort(){++aborted;}
        };
        for(unsigned i=0;i<38;i++){
            x5::Queues queues;Device device{queues,i};
            assert(!x5::replay(layout,layout,queues,1,plan,17,device));
            assert(!queues.ready() && device.aborted==1 && device.index==i+1);
        }
    }
    {
        X5Trend trend{};
        assert(x5_trend(&trend,x5_power(10,100,0,0,5,0,2,0))==5);
        assert(!x5_trend(&trend,x5_power(-1,100,-1,-1,-1,-1,-1,0)));
        assert(x5_trend(&trend,x5_power(14,100,1,1,5,5,2,0))==16);
        for(int n=1450;n<1500;n++){
            auto p=x5_power(n,10000,1,1,5,5,2,0);
            assert(p.percent==15 && !p.recovered && !x5_trend(&trend,p));
        }
        assert(x5_trend(&trend,x5_power(15,100,1,1,5,5,1,0))==10);
        X5ClockPair start{1000000000,900000000,100};
        assert(x5_suspended_ms(start,{4000000000,1900000000,200})==2000);
        assert(x5_suspended_ms(start,{4000000000,3900000200,200})==0);
        assert(x5_suspended_ms(start,{4000000000,3900001000,200})==-1);
        assert(x5_suspended_ms(start,{4000000000,1900000000,1000001})==-1);
        assert(x5_suspended_ms(start,{1,1900000000,100})==-1);
        assert(x5_suspended_ms(start,{4000000000,1,100})==-1);
        assert(x5_suspended_ms({0,0,0},start)==-1);
    }
    {
        const X5Layout layout{1ull<<32,2ull<<32,256ull<<20,256ull<<20};
        const uint64_t bar=0x800000000ull;
        assert(x5::hdmiRegisters(4*0x1a8ee) && !x5::hdmiRegisters(4*0x1a8ed));
        assert(x5::hdmiScanout(layout,bar,bar+X5_EXT_BEGIN,layout.mc+X5_EXT_BEGIN,1920*1080*4));
        assert(!x5::hdmiScanout(layout,bar,bar+X5_EXT_BEGIN,layout.mc+X5_EXT_BEGIN,17*X5_MIB));
        assert(!x5::hdmiScanout(layout,UINT64_MAX,1,layout.mc+X5_EXT_BEGIN,4096));
    }
    {
        const uint16_t ids[]={0x15b9,0x15ba,0x15c0,0x15c1};
        for(unsigned fault=0;fault<6;fault++){
            unsigned bits=0;
            auto route=[&](unsigned i,bool on)->uint16_t{
                if(!on){bits&=~(1u<<i);return 0;}
                if(i==fault)return 0;
                bits|=1u<<i;return ids[(i==3 && fault==4)?0:i];
            };
            assert(x5::routeGroup(4,true,route)==(fault==5?4u:0u));
            assert(bits==(fault==5?15u:0u));
            assert(!x5::routeGroup(4,false,route) && bits==0);
        }
    }
    {
        assert(x5_target(0x1002,0x1900,0xba,0x1d05,0x5008));
        assert(!x5_target(0x1002,0x1900,0x1ba,0x1d05,0x5008));
        uint8_t pixels[]={0,0,255,255,1,2,0,0,255,255,3,4};
        assert(x5_pixels(pixels,sizeof pixels,1,2,6,1));
        assert(!x5_pixels(pixels,11,1,2,6,1) && !x5_pixels(pixels,12,1,2,6,0));
        assert(!x5_pixels(pixels,12,1,2,0,1) && !x5_pixels(pixels,12,SIZE_MAX,2,6,1));
        for(unsigned i=0;i<12;i++){
            pixels[i]^=1;
            assert(bool(x5_pixels(pixels,12,1,2,6,1))==(i%6>=4));
            pixels[i]^=1;
        }
    }
    {
        X5Vbl a{1,116,4,8,99},b{2000000001,356,5,11,120},d{};
        assert(x5_vbl_delta(a,b,&d) && d.ticks==240 && d.timer==1 && d.service==3 && d.late_us==21);
        assert(!x5_vbl_delta(b,a,&d) && !x5_vbl_delta(a,b,nullptr));
        b.ticks=116;assert(x5_vbl_delta(a,b,&d) && !d.ticks);
        b.ns+=2000000000;assert(!x5_vbl_delta(a,b,&d));
        b.ns-=2000000000;b.timer=0;assert(!x5_vbl_delta(a,b,&d));
    }
    {
        uint8_t p[]={208,240,16,255,209,240,17,255,0,0,209,241,16,255,208,241,17,255,0,0};
        assert(x5_pattern(p,sizeof p,2,2,10,16));
        assert(!x5_pattern(p,sizeof p,2,2,10,17));
        assert(!x5_pattern(p,19,2,2,10,16));
        assert(!x5_pattern(p,sizeof p,2,2,0,16));
        for(unsigned i=0;i<sizeof p;i++){
            p[i]^=1;
            assert(bool(x5_pattern(p,sizeof p,2,2,10,16))==(i%10>=8));
            p[i]^=1;
        }
    }
    {
        char buf[128]={};
        const char *path="/Test/NVMTLDriver.bundle/Contents/MacOS/NVMTLDriver";
        assert(x5_sibling(path,buf,sizeof buf) && !strcmp(buf,"/Test/nvmtl/libvulkan_radeon.dylib"));
        size_t n=strlen(buf);
        assert(!x5_sibling(path,buf,n) && x5_sibling(path,buf,n+1));
        assert(!x5_sibling("NVMTLDriver",buf,128) && !x5_sibling(nullptr,buf,128));
    }
    {
        uint32_t data[256];
        for(unsigned i=0;i<128;i++){
            data[2*i]=uint32_t((uint64_t(i)*1664525+1013904223)^(i/8));
            data[2*i+1]=32;
        }
        assert(x5_compute(data,sizeof data,128,32));
        for(auto &v:data){
            v^=1;
            assert(!x5_compute(data,sizeof data,128,32));
            v^=1;
        }
        assert(!x5_compute(data,sizeof data-1,128,32));
        assert(!x5_compute(nullptr,0,128,32) && !x5_compute(data,sizeof data,0,32));
        assert(!x5_compute(data,sizeof data,SIZE_MAX,32) && !x5_compute(data,sizeof data,128,64));
        for(unsigned i=0;i<128;i++)data[2*i+1]=64;
        assert(x5_compute(data,sizeof data,128,64) && !x5_compute(data,sizeof data,128,0));
    }
    return 0;
}
