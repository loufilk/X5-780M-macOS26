#pragma once
#include <stdint.h>
// Only for the pinned nine files verified by firmware26.py. Offsets below are
// word indexes into the individual Phoenix file headers, never GPU addresses.
namespace x5fw {
enum class FwFile : unsigned {};
constexpr unsigned kFwFileCount=8,kMaxFwLoads=17;
struct FwLoad { FwFile file;uint32_t offset,size,fw_type,dst; };
struct Header {
    const uint8_t *p;uint64_t n;
    uint32_t operator[](unsigned i) const{
        const uint8_t *b=p+i*4;
        return b[0]|(uint32_t(b[1])<<8)|(uint32_t(b[2])<<16)|(uint32_t(b[3])<<24);
    }
    bool valid(uint32_t bytes,uint32_t version,unsigned ip) const {
        return p && n>=256 && n<=(4u<<20) && (*this)[0]==n && (*this)[1]==bytes &&
            (*this)[2]==version && (*this)[3]==ip && (*this)[6]==256 &&
            (*this)[5] && (*this)[5]<=n-256;
    }
};
inline bool toc_payload(const uint8_t *p,uint64_t n,uint32_t &off,uint32_t &len){
    Header a{p,n};if(!a.valid(68,1,13))return false;
    off=a[6];len=a[5];return true;
}
inline unsigned fw_plan(const uint8_t *const *files,const uint64_t *sizes,FwLoad *out){
    constexpr unsigned lengths[]={44,44,44,64,72,72,48,204};
    FwLoad plan[kMaxFwLoads]={};unsigned count=0;
    for(unsigned i=0;i<8;i++){
        Header a{files[i],sizes[i]};
        if(!a.valid(lengths[i],i==7?0x30002:i==3?2:1,i==3?6:11))return 0;
        auto put=[&](unsigned off,unsigned len,unsigned type,unsigned dst){
            if(!len || (len|off)&3 || off<256 || off>a.n || len>a.n-off ||
               dst>=0x1000000 || len>0x1000000-dst || count>=kMaxFwLoads)return false;
            for(unsigned j=0;j<count;j++){
                const auto &y=plan[j];
                if(type==y.fw_type || (y.dst<dst+len && dst<y.dst+y.size) ||
                   (unsigned(y.file)==i && y.offset<off+len && off<y.offset+y.size))return false;
            }
            plan[count++]={FwFile(i),off,len,type,dst};
            return true;
        };
        if(i<3){
            // MEC excludes its trailing jump table. PFP and ME include theirs.
            if(i==2 && (a[10]>a[5]/4 || a[9]!=a[5]/4-a[10]))return 0;
            if(!put(a[6],i==2?a[9]*4:a[5],i==0?2:i==1?1:4,i<<20))return 0;
        }else if(i==3){
            if(!put(a[6],a[9],71,0x380000)||!put(a[12],a[13],72,0x3c0000))return 0;
        }else if(i<=5){
            unsigned dst=i==4?0x400000:0x480000;
            if(!put(a[10],a[9],i==4?33:81,dst)||!put(a[13],a[12],i==4?34:82,dst+0x40000))return 0;
        }else if(i==6){
            if(a[11]>a.n-256 || !put(256,a[8],68,0x500000)||!put(256+a[11],a[10],69,0x600000))return 0;
        }else if(!put(a[34],a[33],20,0x700000)||!put(a[38],a[37],21,0x720000)||
                 !put(a[40],a[39],26,0x800000)||!put(a[42],a[41],48,0x840000)||
                 !put(a[46],a[45],25,0x880000)||!put(a[6],a[5],8,0x300000))return 0;
    }
    for(unsigned i=0;i<count;i++)out[i]=plan[i];
    return count;
}
}
