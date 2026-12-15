#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#include <cstring>
namespace x5 {
constexpr size_t maxStream=64u<<20;
inline bool nal(std::vector<uint8_t>& out,const uint8_t *src,size_t n) {
    if(!src || !n || (src[0]&0x80) || n>maxStream-4 || out.size()>maxStream-4-n) return false;
    out.insert(out.end(),{0,0,0,1});
    out.insert(out.end(),src,src+n);
    return true;
}
inline bool annex(std::vector<uint8_t>& out,const uint8_t *p,size_t n,unsigned length) {
    if(!p || !n || n>maxStream || (length!=1 && length!=2 && length!=4)) return false;
    const auto initial=out.size();
    while(n>=length){
        uint32_t len=0;
        for(unsigned i=0;i<length;i++) len=(len<<8)|*p++;
        n-=length;
        if(len>n || !nal(out,p,len)){ out.resize(initial); return false; }
        p+=len;n-=len;
    }
    if(n) out.resize(initial);
    return n==0;
}
struct Plane {
    const uint8_t *bytes;
    uint64_t size;
    uint32_t stride,x,y,width,rows;  // x and width in bytes
    bool valid() const {
        if(!bytes || !width || !rows || stride<width || x>stride-width) return false;
        const uint64_t last=uint64_t(y)+rows-1;
        return size>=x+width && last<=(size-x-width)/stride;
    }
    bool copy(void *to,size_t pitch,size_t capacity) const {
        if(!valid() || !to || pitch<width || capacity<width || rows-1>(capacity-width)/pitch) return false;
        for(unsigned i=0;i<rows;i++)
            std::memcpy(static_cast<uint8_t*>(to)+i*pitch,bytes+(uint64_t(y)+i)*stride+x,width);
        return true;
    }
};
struct Image {
    Plane y,uv;
    uint32_t w,h,bpc;
    bool valid() const {
        if(!w || !h || w>8192 || h>8192 || (w|h)&1 || (bpc!=8 && bpc!=10)) return false;
        return y.width==w*(bpc==10?2:1) && y.width==uv.width && y.rows==h && uv.rows==h/2 &&
            y.valid() && uv.valid();
    }
};
using Receive=int(*)(void*,const Image&);
int submit(bool hevc,const std::vector<uint8_t>& stream,Receive sink,void* opaque,bool simulation,unsigned repeats=1);
}
