#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "X5Boot.hpp"
#include "X5Payloads.hpp"
#include "X5Progress.h"
#include "X5Gart.h"
#include "X5Mes.h"
#include "X5MesOwner.hpp"
#include "X5Budget.h"
#include <initializer_list>
#include "X5Provider.h"
#include "X5Readback.h"
#include "X5Metal.h"
#include "X5Pci.hpp"
#include "X5Registry.h"
#include "X5BlitTrial.h"
#include "store_test.hpp"
#include "group_test.hpp"
#include "edge_test.hpp"
int main(){
    edges::check();
    groups::test();
    store_test::check();
    {
        uint64_t input[7]={5,1,2,3,4,5,6};
        uint32_t out[6]={};
        assert(x5::pspWords(input,7,out) && out[5]==6);
        for(auto &v:input){v+=1ull<<32;assert(!x5::pspWords(input,7,out));v-=1ull<<32;}
        assert(!x5::pspWords(input,6,out) && !x5::pspWords(nullptr,7,out));
        uint32_t slot=0;
        for(uint32_t p=0;p<2048;p++){
            bool valid=p<1024 && p%16==0;
            assert(x5::pspSlot(p,1024,16,1,slot)==valid);
            if(valid)assert(slot==p/16);
        }
        assert(!x5::pspSlot(0,1024,16,UINT32_MAX,slot));
        assert(!x5::pspSlot(0,1024,0,1,slot) && !x5::pspSlot(0,1023,16,1,slot));
    }
    {
        for(unsigned i=0;i<18;i++){
            const auto &p=x5::payloads[i];
            assert(p.size && !((p.size|p.offset)&3) && p.offset+p.size<=0x1000000);
            for(unsigned j=0;j<i;j++)assert(x5::payloads[j].kind!=p.kind);
        }
    }
    {
        x5::Startup boot;
        using S=x5::Startup::Step;
        uint8_t bytes[4096]={};
        assert(boot.step()==S::Toc && !boot.ready());
        assert(!boot.permits(S::Reserve) && !boot.stage(4,bytes,4));
        assert(!boot.stage(0,nullptr,4) && !boot.stage(0,bytes,0) && !boot.stage(0,bytes,3));
        assert(boot.stage(0,bytes,4) && !boot.stage(0,bytes,4));
        assert(!boot.stage(4,bytes,2300) && boot.step()==S::Failed);
        boot.reset();
        assert(!boot.complete(S::Toc,true,0) && boot.step()==S::Failed);
        boot.reset();
        assert(!boot.complete(S::Enable,true,1) && !boot.ready());
    }
    {
        for(unsigned q=0;q<2;q++){
            const uint32_t data=q?0x6f7a6f7a:0xfeedf00d;
            for(unsigned n=0;n<4096;n++)
                assert(x5_mes_proof(q,n,n,0,0xdeadbeef,data)==(n==(q?968u:8u)));
            const unsigned size=q?968:8;
            assert(!x5_mes_proof(q,size,size,1,0xdeadbeef,data));
            assert(!x5_mes_proof(q,size,size,0,0,data));
            assert(!x5_mes_proof(q,size,size,0,0xdeadbeef,data^1));
            assert(!x5_mes_proof(q,size,size+1,0,0xdeadbeef,data));
        }
        assert(!x5_mes_proof(2,8,8,0,0xdeadbeef,0x6f7a6f7a));
    }
    {
        uint64_t a[]={X5_PROGRESS_V1,2,11,11,2,3,3,1};
        uint64_t b[]={X5_PROGRESS_V1,2,25,25,3,4,3,1};
        for(unsigned m=1;m<=3;m++)assert(x5_progress_proves(a,b,m));
        assert(!x5_progress_proves(a,b,0) && !x5_progress_proves(a,b,4));
        for(unsigned n=0;n<8;n++){
            auto save=b[n];b[n]=0;assert(!x5_progress_proves(a,b,3));b[n]=save;
        }
        b[4]=2;assert(x5_progress_proves(a,b,1) && !x5_progress_proves(a,b,2));
        b[2]=b[3]=12;b[4]=3;assert(!x5_progress_proves(a,b,1));
        b[4]=UINT64_MAX;assert(!x5_progress_valid(b));
        b[4]=2;b[5]=3;assert(!x5_progress_proves(a,b,3));
        assert(!x5_progress_valid(nullptr));
    }
    {
        X5Aperture a{};
        for(unsigned i=0;i<257;i++){
            X5Layout l{0x8000000000ull+16*i*X5_MIB,0x123400000000ull+16*i*X5_MIB,
                       (192+16*i)*X5_MIB,256*X5_MIB};
            assert(x5_aperture(l,&a) && a.low*0x40000ull==l.mc && (a.high+1)*0x40000ull==l.mc+l.size);
            assert((a.scratch<<12)==l.phys+0x2440000ull && a.fault==a.scratch+1 && a.scratch>UINT32_MAX);
            l.mc++;assert(!x5_aperture(l,&a));
        }
    }
    {
        unsigned allowed=0;
        for(unsigned wp=0;wp<=1024;++wp)for(unsigned seq=0;seq<=8;++seq){
            int ok=x5_mes_room(wp,seq,256,12);
            assert(ok==(wp==128*seq && seq<8));
            allowed+=ok;
        }
        assert(allowed==8 && !x5_mes_room(0,0,512,0) && !x5_mes_room(0,0,256,244));
        assert(!x5_mes_room(UINT32_MAX,UINT64_MAX,256,8));
        assert(x5_mes_done(1,1,1) && !x5_mes_done(1,0x100000001ull,1) &&
               !x5_mes_done(1,1,0x100000001ull) && !x5_mes_done(1,1,2));
    }
    {
        int a=0,b=0;
        x5::MesOwner session;
        assert(!session.begin(nullptr) && session.begin(&a) && !session.begin(&b));
        session.release(&a);session.finish();
        assert(session.state()==X5_INTERRUPTED && !session.begin(&b));
        session.reset();assert(session.begin(&b));session.finish();session.release(&b);
        assert(session.state()==X5_COMPLETE && !session.begin(&a));
    }
    {
        int a=0,b=0;
        x5::MesOwner s;
        assert(s.allows(&a) && s.begin(&a) && s.allows(&a) && !s.allows(&b));
        s.release(&a);assert(!s.allows(&b) && !s.allows(&a));
        s.reset();assert(s.begin(&b));s.finish();assert(!s.allows(&b));
    }
    {
        assert(x5_mes_region(X5_GART_PT,1024,0));
        assert(!x5_mes_region(X5_GART_PT,1024,1) && !x5_mes_region(0x2540000,4,1));
        assert(x5_mes_region(0x2570000,1024,1) && !x5_mes_region(0x2570000,4,3));
        assert(!x5_mes_region(0x2576ffc,8,1) && !x5_mes_region(UINT64_MAX-3,4,0));
        assert(!x5_mes_region(X5_TMR_OFF,4,0) && !x5_mes_region(X5_RING_OFF,4,0));
        for(unsigned n=0;n<2048;n++)assert(x5_mes_region(0x2510000,n,0)==(n>0 && n<=1024 && !(n&3)));
    }
    {
        assert(x5_budget_ms(nullptr,1)==5000 && x5_budget_ms("",0)==60000);
        for(auto s:{"123oops","-1","99999999999999999999999","60001","0"," 1"})assert(x5_budget_ms(s,1)==5000);
        assert(x5_budget_ms("1",1)==1 && x5_budget_ms("60000",1)==60000);
        for(long i=1;i<=60000;i++){
            long end=0;
            unsigned n=0;
            while(auto slice=x5_slice_ms(i,end)){end+=slice;assert(++n<=5);}
            assert(end==10*i && x5_slice_ms(i,10*i-1)==1);
        }
    }
    {
        uint64_t a[]={X5_PROGRESS_V1,2,11,10,2,3,3,1};
        uint64_t b[]={X5_PROGRESS_V1,2,11,11,2,3,3,1};
        assert(x5_progress_follows(a,a) && x5_progress_follows(a,b) && !x5_progress_follows(b,a));
        assert(!x5_progress_proves(a,b,1) && !x5_progress_proves(a,b,2));
        for(int n=1;n<6;n++){
            auto v=b[n];b[n]=v-1;
            assert(!x5_progress_follows(a,b) || n==3);b[n]=v;
        }
        b[2]=b[3]=12;assert(!x5_progress_follows(a,b));
        b[4]=3;b[5]=4;assert(!x5_progress_follows(a,b));
        b[2]=b[3]=UINT64_MAX;
        assert(x5_progress_follows(a,b) && x5_progress_proves(a,b,3));
        assert(!x5_progress_follows(nullptr,b) && !x5_progress_follows(a,nullptr));
        a[2]=a[3]=UINT64_MAX-1;a[4]=UINT64_MAX-2;a[5]=1;
        b[4]=UINT64_MAX-1;b[5]=1;
        assert(x5_progress_proves(a,b,2) && !x5_progress_proves(a,b,1));
    }
    {
        X5Commands a{10,6,3},b{10,7,3};
        assert(x5_one_submit(a,b) && !x5_one_submit(b,a) && !x5_one_submit(a,a));
        assert(!x5_one_submit({11,7,4},{12,8,4}));
        assert(!x5_one_submit(a,{12,8,3}) && !x5_one_submit(a,{12,7,4}));
        assert(!x5_commands_follow(a,{9,6,3}) && !x5_commands_follow(a,{20,5,3}));
        assert(!x5_commands_follow(a,{10,7,2}) && !x5_commands_valid({0,0,1}));
        assert(!x5_commands_valid({UINT64_MAX,UINT64_MAX,1}));
        assert(x5_one_submit({UINT64_MAX,UINT64_MAX-1,0},{UINT64_MAX,UINT64_MAX,0}));
        for(uint64_t n=0;n<16;n++)for(uint64_t s=0;s<20;s++)for(uint64_t d=0;d<20;d++){
            assert(!!x5_commands_valid({n,s,d})==(s+d<=n));
            assert(!!x5_one_submit({n,s,d},{n,s+1,d})==(s+d<n));
        }
    }
    {
        alignas(8) int a=0,b=0;
        x5::BootSession boot;
        assert(!boot.begin(nullptr) && boot.begin(&a) && !boot.begin(&b));
        assert(!boot.accepts(&b,3,0) && !boot.accepts(&a,2,0) && !boot.accepts(&a,3,1));
        assert(!boot.seal(&a,true) && !boot.acknowledge(&b,3,0,1,2));
        boot.close(&b);
        assert(boot.held(&a) && !boot.acknowledge(&a,3,0,1,0));
        assert(boot.state()==X5_INTERRUPTED && !boot.begin(&a));
        for(unsigned lost=0;lost<=3;++lost){
            boot.reset();
            assert(boot.begin(&a));
            unsigned k=0;
            for(unsigned msg:{3u,2u,0x16u}){
                assert(boot.smu()==k && boot.accepts(&a,msg,msg==0x16));
                if(k++==lost){boot.close(&a);break;}
                assert(boot.acknowledge(&a,msg,msg==0x16,1,0x100));
                assert(!boot.accepts(&a,msg,msg==0x16));
            }
            assert(!boot.seal(&b,true) && !boot.seal(&a,false));
            assert(boot.seal(&a,true)==(lost==3));
            boot.close(&a);
            assert(boot.state()==(lost==3?X5_COMPLETE:X5_INTERRUPTED));
            assert(!boot.begin(&a) && !boot.begin(&b));
        }
    }
    {
        X5Aperture a{};
        X5Layout l{X5_GART_VA,0x300000000ull,256*X5_MIB,256*X5_MIB};
        assert(!x5_aperture(l,&a));
        l.mc-=256*X5_MIB;
        assert(x5_aperture(l,&a));
        l.mc+=16*X5_MIB;
        assert(!x5_aperture(l,&a));
        l.mc=X5_GART_VA+X5_GART_ENTRIES*4096ull;
        assert(x5_aperture(l,&a));
    }
    {
        uint64_t counts[4]={};
        assert(x5_no_refusals(counts,4) && !x5_no_refusals(nullptr,4));
        assert(!x5_no_refusals(counts,3) && !x5_no_refusals(counts,5));
        for(auto &counter:counts){
            for(unsigned i=0;i<64;i++){
                counter=uint64_t(1)<<i;
                assert(!x5_no_refusals(counts,4));
            }
            counter=0;
        }
    }
    {
        static uint8_t data[X5_BYTES];
        unsigned rejected=0,filled=0;
        for(unsigned i=0;i<32;++i){
            memset(data,0xa5,sizeof data);
            X5Clip c=x5_clip(i);
            assert(c.w && c.h && c.x+c.w<=X5_WIDTH && c.y+c.h<=X5_HEIGHT);
            for(unsigned y=0;y<X5_HEIGHT;++y)for(unsigned x=0;x<X5_WIDTH;++x){
                auto *p=data+X5_OFFSET+X5_STRIDE*y+4*x;
                p[0]=i%2?0:255;p[1]=0;p[2]=255-p[0];p[3]=255;
            }
            if(i>=16)for(unsigned dy=0;dy<c.h;dy++)for(unsigned dx=0;dx<c.w;dx++){
                unsigned x=c.x+dx,y=c.y+dy;
                auto *p=data+X5_OFFSET+X5_STRIDE*y+4*x;
                p[0]=uint8_t((x^y)+i*13);p[1]=uint8_t(y+i*31);p[2]=uint8_t(x+i*17);++filled;
            }
            assert(x5_frame(data,sizeof data,i) && !x5_frame(data,sizeof data-1,i));
            assert(!x5_frame(data,sizeof data,i^1) && !x5_frame(data,sizeof data,i+32));
            for(unsigned j:{0u,255u,256u,1279u,1280u,1535u,256u+143u*1280u,
                            unsigned(X5_BYTES)-257,unsigned(X5_BYTES)-256,unsigned(X5_BYTES)-1,
                            unsigned(X5_OFFSET)+c.y*X5_STRIDE+c.x*4+2}){
                data[j]^=128;assert(!x5_frame(data,sizeof data,i));++rejected;data[j]^=128;
            }
        }
        assert(!x5_frame(nullptr,X5_BYTES,1) && rejected==352 && filled>0);
        printf("Clip checks: %u raster pixels, %u corruptions rejected\n",filled,rejected);
    }
    {
        uint64_t cases[]={0,1,2,255,65535,INT32_MAX-1,INT32_MAX,UINT32_MAX,UINT64_MAX};
        unsigned checks=0;
        for(auto x:cases)for(auto y:cases)for(auto w:cases)for(auto h:cases){
            bool accepted=x<=INT32_MAX && y<=INT32_MAX && w<=INT32_MAX && h<=INT32_MAX &&
                          x+w<=INT32_MAX && y+h<=INT32_MAX;
            assert(!!x5_scissor(x,y,w,h)==accepted);++checks;
        }
        assert(checks==6561);
        puts("6561 scissor bounds checked");
    }
    {
        X5Blit a{0,0,0,256,144,1,0,0,0,0,1,256,1280,184320,184832,0};
        assert(x5_blit_shape(a));
        for(auto field:{&X5Blit::x,&X5Blit::y,&X5Blit::z,&X5Blit::w,&X5Blit::h,&X5Blit::d,
                        &X5Blit::level,&X5Blit::baseLevel,&X5Blit::slice,&X5Blit::baseSlice,
                        &X5Blit::offset,&X5Blit::row}){
            X5Blit bad=a;bad.*field=UINT64_MAX;assert(!x5_blit_shape(bad));
        }
        a.volume=1;a.depth=16;a.length=UINT64_MAX;a.perImage=184320;
        unsigned total=0;
        for(unsigned i=0;i<6;++i)for(unsigned z=0;z<=16;++z)for(unsigned count=0;count<=17;++count){
            a.z=z;a.d=count;a.level=i;
            unsigned limit=(16u>>i)?(16u>>i):1u;
            assert(!!x5_blit_shape(a)==(count && z+count<=limit));++total;
        }
        a.z=0;a.d=2;a.level=0;a.perImage=UINT64_MAX;
        assert(!x5_blit_shape(a));
        a.perImage=0;a.row=0;assert(!x5_blit_shape(a));
        assert(total==1836);
        puts("1836 volume copy shapes checked");
    }
    {
        X5Copy c{256,144,1,0,0,0,0,256,144,1,1,4,1280,256,184832,0};
        assert(x5_row_texels(c)==320);
        c.bytes=256+143*1280+1024;assert(x5_row_texels(c)==320);
        --c.bytes;assert(!x5_row_texels(c));
        c.offset=UINT64_MAX-511;c.bytes=UINT64_MAX;assert(!x5_row_texels(c));
        c={13,11,1,0,0,0,0,13,11,4,4,16,0,0,192,0};
        unsigned accepted=0;
        for(unsigned x=0;x<14;++x)for(unsigned y=0;y<12;++y)
        for(unsigned w=1;w<=14;++w)for(unsigned h=1;h<=12;++h){
            c.x=x;c.y=y;c.w=w;c.h=h;
            bool valid=x%4==0 && y%4==0 && x+w<=13 && y+h<=11 &&
                (x+w==13 || w%4==0) && (y+h==11 || h%4==0);
            assert(!!x5_row_texels(c)==valid);accepted+=valid;
        }
        assert(accepted==60);
        c={128,64,16,3,1,0,0,16,8,1,1,4,0,0,512,1};
        assert(x5_row_texels(c)==16);c.layer=2;assert(!x5_row_texels(c));
        c.volume=0;assert(x5_row_texels(c)==16);c.level=32;assert(!x5_row_texels(c));
        assert(x5_level(UINT32_MAX,32)==1);
        puts("28224 compressed block rectangles, 60 legal edge copies");
    }
    {
        static uint8_t src[X5_BYTES],dst[X5_BYTES];
        for(unsigned frame=0;frame<32;frame++){
            memset(src,0xa5,sizeof src);memset(dst,0xa5,sizeof dst);
            x5_seed_upload(src,frame);
            assert(!x5_roundtrip(src,dst,sizeof src,frame));
            memcpy(dst,src,sizeof src);
            assert(x5_roundtrip(src,dst,sizeof src,frame));
            assert(!x5_roundtrip(src,src,sizeof src,frame) && !x5_roundtrip(src,dst,sizeof src,frame+1));
            for(unsigned off:{0u,256u,1279u,1280u,unsigned(X5_BYTES)-1}){
                dst[off]^=1;assert(!x5_roundtrip(src,dst,sizeof src,frame));
                src[off]^=1;assert(!x5_roundtrip(src,dst,sizeof src,frame));
                src[off]^=1;dst[off]^=1;
            }
        }
    }
    {
        unsigned total=0;
        const uint64_t dims[]={0,1,2,3,4,12,128,1024,UINT32_MAX/2,UINT32_MAX,UINT64_C(1)<<32,UINT64_MAX};
        for(uint64_t n:dims)for(uint64_t l:dims){
            for(unsigned mode=0;mode<2;mode++){
                bool valid=n && l && n<=UINT32_MAX && l<=UINT32_MAX && (!mode || n*l<=UINT32_MAX);
                assert(!!x5_dispatch_axis(n,l,mode)==valid);++total;
            }
            assert(!!x5_indirect_args(n,l)==(!(l%4) && n>=12 && l<=n-12));++total;
        }
        assert(total==432);
        puts("432 Metal compute argument boundaries checked");
    }
    {
        using namespace x5;
        const PciWindows w{{0x100000000ull,256*X5_MIB},{0x90000000,2*X5_MIB},{0x91000000,512*1024}};
        assert(windows(w));
        for(unsigned i=0;i<65536;++i)for(unsigned mode=0;mode<2;++mode)
            assert(pciCommand(i,mode)==(i<65535 && (i&2) && (!mode || (i&4))));
        for(auto member:{&PciWindows::fb,&PciWindows::bells,&PciWindows::regs}){
            PciWindows p=w;auto &b=p.*member;
            b.base=0;assert(!windows(p));
            b=w.*member;b.base|=1;assert(!windows(p));
            b=w.*member;b.base=UINT64_MAX-4095;assert(!windows(p));
            b=w.*member;b.length=0;assert(!windows(p));
            b=w.*member;b.length--;assert(!windows(p));
            for(const auto other:{w.fb,w.bells,w.regs})if(other.base!=(w.*member).base){
                b=w.*member;b.base=other.base+other.length-4096;assert(!windows(p));
            }
        }
        auto p=w;p.regs.length=0x6a000;assert(!windows(p));
        p=w;p.regs.base=p.bells.base+p.bells.length;assert(windows(p));
        assert(!flushDword(0,4096) && !flushDword(3,4096) && !flushDword(4096,4096));
        assert(flushDword(4092,4096)==1023 && !flushDword(0xfffffffcu,0xffffffffu));
        puts("131072 PCI command and 23 BAR layout checks passed");
    }
    {
        unsigned accepted=0,total=0;
        for(unsigned s=0;s<4;++s)for(unsigned b=0;b<4;++b)for(unsigned m=0;m<4;++m)
        for(unsigned active=0;active<2;++active)for(unsigned ready=0;ready<2;++ready){
            unsigned phase=x5_checkpoint(s,b,m,active,ready);
            if(phase){
                assert(active && (phase==X5_COLD?(!s && !b && !m && !ready):
                    (s==2 && b==2 && (phase==X5_FIRMWARE?(!m && !ready):(phase==X5_QUEUES && m==2 && ready)))));
                ++accepted;
            }
            ++total;
        }
        assert(accepted==3 && total==256);
        puts("Three stable checkpoints among 256 registry states");
    }
    {
        uint64_t identity[]={X5_BIND_V1,1001,1004,7,0x19001002,0x50081d05,0xba,12,13,3,3};
        uint64_t pin[X5_BIND_LEN]{},progress[]={X5_PROGRESS_V1,7,0,0,0,0,3,1};
        assert(x5_sample(pin,identity,progress) && x5_binding_same(pin,identity));
        for(unsigned i=0;i<X5_BIND_LEN;i++){
            for(unsigned j=0;j<64;j++){
                identity[i]^=UINT64_C(1)<<j;
                assert(!x5_sample(pin,identity,progress));
                identity[i]^=UINT64_C(1)<<j;
                assert(x5_binding_same(pin,identity));
            }
        }
        progress[1]++;
        assert(!x5_sample(pin,identity,progress) && x5_binding_same(pin,identity));
        memset(pin,0,sizeof pin);pin[1]=1;progress[1]--;
        assert(!x5_sample(pin,identity,progress));
        puts("704 device binding bit flips rejected");
    }
    {
        unsigned slicesChecked=0;
        for(unsigned block:{1u,4u})for(unsigned w=1;w<=13;++w)for(unsigned height=1;height<=11;++height)
        for(unsigned pad:{0u,1u,3u})for(unsigned count=1;count<=5;++count){
            uint32_t bytes=block==1?4:16;
            uint32_t tight=((w+block-1)/block)*bytes;
            uint32_t rows=(height+block-1)/block;
            uint32_t stride=tight+pad*bytes;
            uint64_t active=(rows-1)*stride+tight;
            X5Copy a{w,height,7,0,2,0,0,w,height,block,block,bytes,stride,256,0,1};
            for(uint64_t step:{uint64_t(0),active,active+2*bytes}){
                const uint64_t pitch=step?step:stride*rows;
                a.bytes=256+(count-1)*pitch+active;
                X5CopyPlan plan{};
                assert(x5_copy_plan(a,count,step,bytes,&plan) && plan.end==a.bytes);
                assert(plan.spacing==pitch && plan.rowTexels==stride/bytes*block);
                --a.bytes;
                plan={11,12,13};
                assert(!x5_copy_plan(a,count,step,bytes,&plan));
                assert(plan.spacing==11 && plan.end==12 && plan.rowTexels==13);
                ++a.bytes;
                if(count>1){
                    if(active>bytes)assert(!x5_copy_plan(a,count,active-bytes,bytes,&plan));
                    assert(!x5_copy_plan(a,count,active+1,bytes,&plan));
                }
                ++slicesChecked;
            }
        }
        X5Copy edge{13,11,7,0,2,0,0,13,11,4,4,16,64,0,UINT64_MAX,1};
        X5CopyPlan plan{};
        assert(!x5_copy_plan(edge,0,0,16,&plan) && !x5_copy_plan(edge,6,0,16,&plan));
        assert(!x5_copy_plan(edge,5,UINT64_MAX-15,16,&plan));
        assert(!x5_copy_plan(edge,1,0,0,&plan) && !x5_copy_plan(edge,1,0,16,nullptr));
        edge.offset=8;assert(!x5_copy_plan(edge,1,0,16,&plan));
        edge.volume=0;edge.offset=0;assert(!x5_copy_plan(edge,2,0,16,&plan));
        assert(slicesChecked==12870);
        puts("12870 complete slice layouts and truncated last rows checked");
    }
    {
        uint8_t b[X5_BLIT_LENGTH];
        assert(!x5_blit_pattern(b,sizeof b,4,1) && !x5_blit_pattern(b,sizeof b-1,0,1));
        assert(!x5_blit_matches(nullptr,sizeof b,0) && !x5_blit_matches(b,sizeof b,4));
        unsigned active=0;
        for(unsigned n=0;n<4;++n){
            assert(x5_blit_pattern(b,sizeof b,n,0) && !x5_blit_matches(b,sizeof b,n));
            active+=x5_blit_pattern(b,sizeof b,n,1);
            assert(x5_blit_matches(b,sizeof b,n) && !x5_blit_matches(b,sizeof b-1,n));
            for(unsigned i=0;i<sizeof b;++i){
                b[i]^=1;
                assert(!x5_blit_matches(b,sizeof b,n));
                b[i]^=1;
            }
        }
        assert(active==4437);
        puts("65536 Metal plane byte faults rejected");
    }
    puts("X5 host checks passed");
}
