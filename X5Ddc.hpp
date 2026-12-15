#pragma once
#include "X5Head.hpp"
namespace x5 {
// DDC1..4 are GPIO pairs, not HPD indices. The board wiring must be
// supplied separately. Never probe pins by scanning all connectors.
struct Port {
    unsigned ddc,hpd;
    bool valid() const { return ddc>=1 && ddc<=4 && hpd<=3; }
    bool present(volatile const uint32_t *r) const {
        if(!r || !valid()) return false;
        const auto route=r[0x21b1], sense=r[0x1f14+hpd*8];
        // DIG1 HPD_SELECT, HDMI (TMDS), HPD_SENSE and delayed sense.
        return route!=UINT32_MAX && sense!=UINT32_MAX && ((route>>28)&7)==hpd &&
               ((route>>16)&7)==3 && (sense&0x12)==0x12;
    }
};
struct Plug {
    unsigned stable{0},age{0};
    enum Action { Wait,Connect,Disconnect };
    Action step(bool present,bool exposed){
        if(present){ if(stable<2) ++stable; } else stable=0;
        if(!present){ age=0;return exposed?Disconnect:Wait; }
        if(exposed || stable<2) return Wait;
        if(age){--age;return Wait;}
        age=9;return Connect;
    }
};
// Open drain. Writing zero to EN releases a line. Restore only the two
// pin bits we own. Never switch an AUX pad to DDC or force a high level.
template<class Delay> struct DdcPins {
    volatile uint32_t *gpio;
    Delay delay;
    static constexpr uint32_t clk=1,data=0x100,lines=0x101;
    uint32_t a=0;
    void write(unsigned index,uint32_t bits){
        gpio[index]=(gpio[index]&~lines)|(bits&lines);
        (void)gpio[index];
    }
    bool begin(){
        if(!gpio || (gpio[0]&(lines|0x10000)) || gpio[1]==UINT32_MAX ||
           gpio[2]&lines || !high(lines)) return false;
        a=gpio[1]&lines;
        write(1,0); write(0,lines);delay(5);
        if((gpio[0]&lines)==lines && high(lines)) return true;
        restore();return false;
    }
    void restore(){write(2,0);write(0,0);write(1,a);}
    bool high(uint32_t mask) const { auto v=gpio[3];return v!=UINT32_MAX && (v&mask)==mask; }
    void drive(bool lowClk,bool lowData) {write(2,(lowClk?clk:0)|(lowData?data:0)); delay(5);}
    bool up(bool lowData){
        drive(false,lowData);
        for(unsigned i=0;i<100;i++){if(high(clk))return true;delay(2);}
        return false;
    }
};
template<class Pins> struct Wire {
    Pins &io;
    bool start(){
        if(!io.up(false) || !io.high(Pins::data)) return false;
        io.drive(false,true);io.drive(true,true);return true;
    }
    bool stop(){
        io.drive(true,true);const bool ok=io.up(true);
        io.drive(false,false);
        return ok && io.high(Pins::lines);
    }
    bool bit(bool low,bool *sample=nullptr){
        io.drive(true,low);
        if(!io.up(low)) return false;
        if(sample) *sample=io.high(Pins::data);
        io.drive(true,low);return true;
    }
    bool put(uint8_t v){
        for(int i=7;i>=0;--i) if(!bit(!(v&(1u<<i))))return false;
        bool nack=true;
        return bit(false,&nack) && !nack;
    }
    bool get(uint8_t &v,bool last){
        v=0;
        for(int i=7;i>=0;--i){
            bool x=false;
            if(!bit(false,&x)) return false;
            if(x) v|=uint8_t(1u<<i);
        }
        return bit(!last);
    }
    bool block(unsigned index,uint8_t *out){
        if(!out || index>3 || !io.begin()) return false;
        // Segment pointer is written only for E-EDID blocks >= 2.
        bool ok=start();
        if(index>=2) ok=ok && put(0x60) && put(uint8_t(index>>1)) && start();
        ok=ok && put(0xa0) && put(index&1?128:0) && start() && put(0xa1);
        for(unsigned j=0;ok && j<128;j++) ok=get(out[j],j==127);
        const bool ended=stop();
        io.restore();
        return ok && ended;
    }
};
template<class Bus> bool readSink(Bus &bus,Sink &sink){
    uint8_t tmp[512]{},again[128]{};
    sink.count=sink.supported=sink.used=0;
    if(!bus.block(0,tmp) || tmp[126]>3) return false;
    unsigned n=1+tmp[126];
    for(unsigned i=1;i<n;i++) if(!bus.block(i,tmp+128*i))return false;
    for(unsigned i=n;i>0;--i){
        if(!bus.block(i-1,again))return false;
        for(unsigned j=0;j<128;j++)if(again[j]!=tmp[128*(i-1)+j])return false;
    }
    return sink.load(tmp,n*128);
}
}
