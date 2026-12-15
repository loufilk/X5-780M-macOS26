#include "X5Asan.h"
#include "X5Queues.hpp"
#include "X5Ddc.hpp"
#include "X5Frame.hpp"
#include <cstdio>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif
#include <cstdlib>
#include <vector>
#include <array>
#define REQUIRE(x) do { if(!(x)){std::fprintf(stderr,"R3 check failure line %d: %s\n",__LINE__,#x);std::abort();} } while(0)
static void queues(){
    using namespace x5;
    Gc normal{0,0,0,0,0x242};phx_topology t{};
    REQUIRE(topology(normal,normal,t) && phx_topology_matches(&t,0x1002,0x1900,0xba,0x1d05,0x5008));
    REQUIRE(t.cu_active_number==12 && t.cu_bitmap[0][1]==63 && t.enabled_rb_pipes_mask==15);
    for(unsigned sa=0;sa<4;sa++)for(unsigned u=0;u<4;u++)
        for(unsigned a=0;a<16;a++)for(unsigned b=0;b<16;b++){
            Gc sample{sa<<8,u<<8,a<<4,b<<4,0x242};
            const bool allowed=!(sa|u) && (a|b)!=15;
            REQUIRE(topology(sample,sample,t)==allowed);
            if(allowed) REQUIRE(t.enabled_rb_pipes_mask==(15u&~(a|b)));
            if(!(sample==normal)) REQUIRE(!topology(normal,sample,t));
        }
    for(auto x:{0u,UINT32_MAX,0xdeadbeefu}){
        auto bad=normal;bad.gb=x; REQUIRE(!topology(bad,bad,t));
    }
    REQUIRE(!waitUs(0,0) && !waitUs(101,100) && waitUs(0,100)==1);
    REQUIRE(waitUs(0,50000000)==25 && waitUs(200000,50000000)==1000);
    uint64_t ns=0,spinning=0;
    for(unsigned usec;(usec=waitUs(ns,2000000000));){
        REQUIRE(ns+usec*1000<=2000000000);
        if(usec<1000){
            REQUIRE(ns<200000 || 2000000000-ns<1000000);
            spinning+=usec;
        }
        ns+=1000*usec;
    }
    REQUIRE(ns==2000000000 && spinning==1000);
    Queues q{};
    for(unsigned i=0;i<10000;i++){
        REQUIRE(!q.ready() && !q.canAdopt(2) && q.accept(i&1));
        REQUIRE(!q.ready() && !q.accept(i&1) && q.accept(!(i&1)) && q.ready());
        q.sleep(true);q.sleep(true);
        REQUIRE(!q.ready() && q.epoch()==i+2 && !q.accept(0));
        REQUIRE(!q.wake(false) && !q.accept(1) && q.wake(true));
    }
    q.sleep(false);REQUIRE(!q.wake(true) && q.epoch()==0 && !q.accept(0));
    REQUIRE(drained(3,3,9) && !drained(2,3,9) && !drained(4,3,9) && !drained(UINT64_MAX,3,9));
}
struct Pins {
    static constexpr unsigned data=0x100,lines=0x101;
    bool denied=false,timeout=false,restored=false,nack=false;
    int sample=0,clock=0;std::vector<bool> output;
    bool begin(){return !denied;}
    bool high(unsigned m){
        if(m==lines)return true;
        if(clock==1 || clock==20) return true;  // two STARTs
        if(clock==10 || clock==19 || clock==29) return nack;
        unsigned idx=unsigned(sample++);
        return (idx/8)&(0x80>>(idx%8));
    }
    void drive(bool,bool){}
    bool up(bool low){++clock;output.push_back(!low);return !timeout;}
    void restore(){restored=true;}
};
struct Reader {
    uint8_t bytes[512]{};
    unsigned calls=0,fail=0;bool change=false;
    bool block(unsigned n,uint8_t *to){
        ++calls;if(calls==fail || n>3)return false;
        std::memcpy(to,bytes+128*n,128);
        if(change && !n && calls>1)to[8]^=1;
        return true;
    }
    void seal(unsigned n){
        uint8_t *p=bytes+n*128;p[127]=0;
        for(unsigned i=0;i<127;i++)p[127]-=p[i];
    }
};
static void display(){
    using namespace x5;
    Plug w;
    REQUIRE(w.step(true,false)==Plug::Wait && w.step(true,false)==Plug::Connect);
    REQUIRE(w.step(true,true)==Plug::Wait && w.step(false,true)==Plug::Disconnect);
    REQUIRE(w.step(false,false)==Plug::Wait && w.step(true,false)==Plug::Wait);
    static uint32_t regs[0x21b2]{};
    Port p{2,1};regs[0x21b1]=0x10030000;regs[0x1f1c]=0x12;
    REQUIRE(p.present(regs));regs[0x1f1c]=2;REQUIRE(!p.present(regs));
    for(unsigned i=0;i<=5;i++)for(unsigned j=0;j<=4;j++){
        Port port{i,j};REQUIRE(port.valid()==(i && i<=4 && j<=3));
    }
    uint8_t block[128]{};
    Pins pass{};Wire<Pins> wire{pass};
    REQUIRE(wire.block(0,block) && pass.restored);
    for(unsigned i=0;i<128;i++) REQUIRE(block[i]==i);
    REQUIRE(pass.output[28+9] == false && pass.output[28+128*9]==true);
    for(unsigned i=0;i<3;i++){
        Pins m{};m.denied=i==0;m.timeout=i==1;m.nack=i==2;
        Wire<Pins> bad{m};REQUIRE(!bad.block(0,block) && m.restored==(i!=0));
    }
    Head qhd{};
    qhd.primary=qhd.inUse=0x8700000000ull+X5_EXT_BEGIN;
    qhd.totalH=2719;qhd.totalV=1480;qhd.blankH=2680|(120<<16);qhd.blankV=1460|(20<<16);
    qhd.control=1;qhd.config=8;qhd.pitch=2559;qhd.encoder=0x101;qhd.source=0x1000001;
    Head later=qhd;later.count=72;
    REQUIRE(adopt(qhd,later,qhd.primary,500000000));
    REQUIRE(mode(qhd).length()==14745600 && mode(qhd).length()<=X5_EXT_BYTES);
    REQUIRE(mode(qhd).mHz>=144000 && mode(qhd).mHz<145000);
    later.count=30; REQUIRE(!adopt(qhd,later,qhd.primary,500000000));
    later.count=72;later.pitch=1919;REQUIRE(!adopt(qhd,later,qhd.primary,500000000));
    Reader reader{};auto *p0=reader.bytes;auto *cta=p0+128;
    for(unsigned i=1;i<=6;i++)p0[i]=255;
    p0[18]=1;p0[19]=4;p0[20]=128;p0[126]=1;reader.seal(0);
    cta[0]=2;cta[1]=3;cta[2]=6;cta[4]=0x41;cta[5]=16;reader.seal(1);
    Sink s{};
    REQUIRE(readSink(reader,s) && s.count==2);
    for(int i=1;i<=4;i++){
        auto copy=reader;copy.calls=0;copy.fail=i;
        REQUIRE(!readSink(copy,s) && s.count==0);
    }
    reader.calls=0;reader.change=true;REQUIRE(!readSink(reader,s));
    reader.change=false;reader.bytes[126]=255;REQUIRE(!readSink(reader,s));
    const uint8_t timing[]={88,227,0,160,160,160,41,80,48,32,53,0,0,0,0,0,0,26};
    std::memcpy(p0+54,timing,sizeof timing);p0[126]=0;reader.seal(0);
    REQUIRE(readSink(reader,s) && s.supported==2);
    p0[71]|=128;reader.seal(0);REQUIRE(!readSink(reader,s));
    auto delay=[](unsigned){};
    uint32_t gpio[]={0x8000,0x101,0,0x101};
    DdcPins<decltype(delay)> pins{gpio,delay};
    REQUIRE(pins.begin());pins.drive(false,true);REQUIRE(gpio[2]==0x100 && !gpio[1]);
    pins.restore();REQUIRE(gpio[0]==0x8000 && gpio[1]==0x101 && gpio[2]==0);
    gpio[0]=0x10000;REQUIRE(!pins.begin());gpio[0]=0;gpio[2]=1;REQUIRE(!pins.begin());
}
struct Receiver {
    unsigned bpc,count=0;
    bool stop=false;
    // The consumer owns one reusable staging area. Avoid two virtual memory
    // reservations per callback when testing HD video on Windows ASan.
    std::vector<uint8_t> data{};
    static int send(void *opaque,const x5::Image &f){
        auto *r=static_cast<Receiver*>(opaque);
        REQUIRE(f.valid() && r->bpc==f.bpc);
        if(r->stop) return -17;
        for(auto p:{f.y,f.uv}){
            size_t stride=p.width+24;
            auto &data=r->data;
            data.resize(stride*p.rows);
            std::memset(data.data(),0xcc,data.size());
            REQUIRE(!p.copy(data.data(),stride,stride*(p.rows-1)+p.width-1));
            REQUIRE(p.copy(data.data(),stride,data.size()));
            REQUIRE(data[p.width]==0xcc && data.back()==0xcc);
        }
        r->count++;return 0;
    }
};
int main(int argc,char **argv){
    if(!x5_test_boundary())return 9;
    if(argc==2){
#ifdef _WIN32
        if(_setmode(_fileno(stdin),_O_BINARY)<0) return 2;
#endif
        Reader reader{};
        auto n=std::fread(reader.bytes,1,sizeof reader.bytes,stdin);
        x5::Sink s{};return n && s.load(reader.bytes,uint32_t(n))?0:3;
    }
    queues();display();
    std::vector<uint8_t> data;
    for(unsigned n:{1u,2u,4u}){
        const uint8_t b[]={0,0,0,2,0x65,1,0};
        REQUIRE(x5::annex(data,b+4-n,n+2,n));
        auto before=data;
        REQUIRE(!x5::annex(data,b+4-n,n+3,n) && data==before);
        REQUIRE(!x5::annex(data,b+4-n,n+1,n));
    }
    REQUIRE(!x5::annex(data,data.data(),2,3));
    x5::Plane bad{data.data(),UINT32_MAX,UINT32_MAX,0,UINT32_MAX,4,2};
    REQUIRE(!bad.valid());
    REQUIRE(argc==4 || argc==5);
    int only=0;
    if(argc==5){
        REQUIRE(argv[4][0]>='1' && argv[4][0]<='3' && argv[4][1]==0);
        only=argv[4][0]-'0';
    }
    for(int i=1;i<4;i++){
        if(only && only!=i)continue;
        FILE *f=std::fopen(argv[i],"rb");REQUIRE(f);
        std::fseek(f,0,SEEK_END); long n=std::ftell(f);REQUIRE(n>0);std::rewind(f);
        std::vector<uint8_t> bytes(n);REQUIRE(std::fread(bytes.data(),1,n,f)==size_t(n));std::fclose(f);
        Receiver r{i==3?10u:8u};
        REQUIRE(!x5::submit(i!=1,bytes,Receiver::send,&r,true,2));
        REQUIRE(r.count==(i==1?720:96));
        r.stop=true;REQUIRE(x5::submit(i!=1,bytes,Receiver::send,&r,true)==-17);
        std::printf("stream %d: %u simulated frame callbacks (%u-bit), cancellation OK\n",i,r.count,r.bpc);
    }
    if(only){std::printf("isolated stream %d OK\n",only);return 0;}
    std::puts("X5 R3 OK: 4096 fuse cases, 10000 power cycles, DDC success / NACK / timeout, 912 callbacks with same-pool replay");
}
