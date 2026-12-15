#pragma once
#include "X5Regions.h"
// Read-only DCN 3.1.4 snapshot. Indices below use segment 2 (dwords).
// Match a running verified HDMI pipe. No HPD, PHY, link training or clock writes.
namespace x5 {
struct Head {
    uint32_t totalH,totalV,blankH,blankV,control,count;
    uint32_t config,tiling,blank,pitch,compression,encoder,source;
    uint64_t primary,inUse;
};
inline bool hdmiRegisters(uint64_t bytes){return bytes>=4ull*(0x1a8ed+1);}
inline bool hdmiScanout(const X5Layout &layout,uint64_t bar,uint64_t base,uint64_t primary,uint64_t bytes){
    X5Plan plan{};uint64_t cpu=0;
    if(!x5_plan(layout,&plan) || primary<layout.mc || (primary&4095))return false;
    X5Region scan{primary-layout.mc,bytes};
    return x5_inside(plan.second,scan.offset,scan.bytes) &&
        x5_cpu_mapping(bar,layout.window,scan,&cpu) && cpu==base;
}
inline bool snapshot(volatile const uint32_t *mm,uint64_t bytes,Head &h) {
    if(!mm || bytes<(0x34c0ull+0x21b2+1)*4) return false;
    const volatile uint32_t *r=mm+0x34c0;
    const uint32_t hi=r[0x6e7],activeHi=r[0x702];
    if((hi|activeHi)&0xffff0000u) return false; // VMID 0 only
    h={r[0x1baa],r[0x1baf],r[0x1bab],r[0x1bb6],r[0x1bc1],r[0x1bcc]&0xffffff,
       r[0x6c1],r[0x6c3],r[0x6cf],r[0x6e3],r[0x6f6],r[0x21b2],r[0x218b],
       (uint64_t(hi)<<32)|r[0x6e6],(uint64_t(activeHi)<<32)|r[0x701]};
    return hi==r[0x6e7] && activeHi==r[0x702] && uint32_t(h.primary)==r[0x6e6] &&
           uint32_t(h.inUse)==r[0x701] && h.totalH==r[0x1baa] && h.totalV==r[0x1baf];
}
inline bool blankWidth(uint32_t packed,uint32_t total,uint32_t expected) {
    uint32_t begin=packed&0x7fff,end=(packed>>16)&0x7fff;
    return !(packed&0x80008000u) && begin<total && begin>end && begin-end==expected;
}
struct Mode {
    uint32_t w,h,ht,vt,mHz,flag;
    uint64_t length() const {return uint64_t(w)*h*4;}
    uint64_t period() const {return mHz?1000000000000ull/mHz:0;}
};
inline Mode mode(const Head &h){
    if(h.totalH==2199 && h.totalV==1124) return {1920,1080,2200,1125,60000,1};
    if(h.totalH==2719 && h.totalV==1480)
        return {2560,1440,2720,1481,uint32_t(582000000000ull/(2720*1481)),2};
    return {};
}
inline bool active(const Head &h,uint64_t expectedMc,Mode m) {
    return m.flag && m.ht==h.totalH+1 && m.vt==h.totalV+1 && expectedMc && h.primary==expectedMc && h.inUse==expectedMc &&
        blankWidth(h.blankH,m.ht,m.w) &&
        blankWidth(h.blankV,m.vt,m.h) && h.control!=UINT32_MAX && (h.control&1) &&
        (h.config&0xfff)==8 && !(h.tiling&0x1f) && !(h.blank&1) &&
        !(h.compression&3) && (h.pitch&0x3fff)==m.w-1 &&
        (h.source&0x1100007)==0x1000001 && h.encoder!=UINT32_MAX && (h.encoder&0x101)==0x101;
}
inline bool active(const Head &h,uint64_t mc){return active(h,mc,mode(h));}
inline bool adopt(const Head &a,const Head &b,uint64_t mc,uint64_t elapsedNs,Mode m) {
    if (!active(a,mc,m) || !active(b,mc,m) || a.blankH!=b.blankH || a.blankV!=b.blankV ||
        a.config!=b.config || a.control!=b.control || a.source!=b.source || a.encoder!=b.encoder || a.tiling!=b.tiling ||
        a.compression!=b.compression || a.pitch!=b.pitch || a.blank!=b.blank ||
        elapsedNs<400000000ull || elapsedNs>1100000000ull) return false;
    const uint64_t count=uint64_t((b.count-a.count)&0xffffff)*1000000000ull;
    const uint64_t expected=elapsedNs*m.mHz/1000;
    return (count>=expected?count-expected:expected-count)<=1050000000ull;
}
inline bool adopt(const Head &a,const Head &b,uint64_t mc,uint64_t elapsedNs) {
    return adopt(a,b,mc,elapsedNs,mode(a));
}
inline bool pitchValue(uint32_t old,uint32_t bytes,uint32_t width,uint32_t &value) {
    if(old==UINT32_MAX || !width || bytes%256 || bytes/4<width || bytes/4>0x4000) return false;
    value=(old&~0x3fffu)|(bytes/4-1);
    return true;
}
// EDID is supplied by a separate reader. Never invent the sink's identity.
// Only linear 32-bit modes within the second framebuffer. Descriptors can
// authorize adoption of an already active scanout, never signal generation.
inline Mode detailed(const uint8_t *p){
    if(!p || p[17]&128)return {};
    unsigned clock=p[0]+256u*p[1];
    unsigned w=p[2]+((p[4]&240)<<4), x=p[3]+((p[4]&15)<<8);
    unsigned h=p[5]+((p[7]&240)<<4), y=p[6]+((p[7]&15)<<8);
    unsigned front=p[8]+((p[11]&192)<<2), sync=p[9]+((p[11]&48)<<4);
    unsigned vf=(p[10]>>4)+((p[11]&12)<<2), vs=(p[10]&15)+((p[11]&3)<<4);
    if(!clock || clock>60000 || w<640 || w>2560 || h<480 || h>1600 || w%64 ||
       !front || !sync || front+sync>x || !vf || !vs || vf+vs>y ||
       p[15] || p[16] || (p[17]&0x79)!=0x18 || (w*h*4)%4096 || w*h*4>X5_EXT_BYTES)return {};
    unsigned mhz=uint32_t(uint64_t(clock)*10000000ull/((w+x)*(h+y)));
    if(mhz<48000 || mhz>165000)return {};
    unsigned flag=w==1920 && h==1080 && x==280 && y==45 && clock==14850?1:
                  w==2560 && h==1440 && x==160 && y==41 && clock==58200?2:4;
    return {w,h,w+x,h+y,mhz,flag};
}
struct Sink {
    uint8_t bytes[512]{};
    uint32_t count{0},supported{0},used{0};
    Mode timings[24]{};
    void remember(Mode m){
        if(!m.flag || used>=24)return;
        for(unsigned i=0;i<used;i++){
            const auto &t=timings[i];
            if(t.w==m.w && t.h==m.h && t.ht==m.ht && t.vt==m.vt && t.mHz==m.mHz)return;
        }
        timings[used++]=m;
    }
    Mode observed(const Head &a,const Head &b,uint64_t mc,uint64_t ns) const{
        Mode found{};
        if(!count)return found;
        for(unsigned i=0;i<used;i++){
            if(!adopt(a,b,mc,ns,timings[i]))continue;
            if(found.flag)return {}; // ambiguous clock
            found=timings[i];
        }
        return found;
    }
    bool load(const uint8_t *p,uint32_t length) {
        count=supported=used=0;
        if(!p || length<128 || length>sizeof bytes || length%128 ||
           p[0] || p[7] || p[18]!=1 || (p[19]!=3 && p[19]!=4) ||
           !(p[20]&0x80) || p[126]+1u!=length/128) return false;
        for(unsigned j=1;j<=6;j++) if(p[j]!=255) return false;
        uint32_t modes=0;
        for(unsigned off=0;off<length;off+=128){
            unsigned sum=0;
            for(unsigned j=0;j<128;j++) sum+=p[off+j];
            if (sum&255) return false;
            const auto *b=p+off;
            if(!off){
                for(unsigned j=54;j<126;j+=18){
                    Mode m=detailed(b+j);
                    remember(m);modes|=m.flag;
                }
            } else if(b[0]==2 && b[2]){
                const unsigned end=b[2];
                if(end<4 || end>127) return false;
                for(unsigned j=4;j<end;){
                    const unsigned tag=b[j]>>5,n=b[j]&31;
                    if(++j+n>end) return false;
                    if(tag==2) for(unsigned k=0;k<n;k++) if(b[j+k]==16 || b[j+k]==144){
                        remember({1920,1080,2200,1125,60000,1});modes|=1;
                    }
                    j+=n;
                }
                for(unsigned j=end;j+18<=127;j+=18){
                    Mode m=detailed(b+j);
                    remember(m);modes|=m.flag;
                }
            }
        }
        if(!modes) return false;
        supported=modes;
        __builtin_memcpy(bytes,p,length);
        count=length/128;
        return true;
    }
    const uint8_t *block(uint32_t number) const {
        return number && number<=count ? bytes+(number-1)*128 : nullptr;
    }
};
}
