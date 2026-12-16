// SPDX-License-Identifier: MIT
// A positive result requires real compressed samples and decoded pixels, not a capability flag.
#include "../X5Video.h"
#include "CodecPattern.hpp"
#include <VideoToolbox/VideoToolbox.h>
#include <cstdio>
#include <mutex>

namespace {
using namespace x5codec;
constexpr unsigned fps=30;
struct Trial {
    unsigned bits,count=0,seen=0;
    OSType format;
    std::mutex lock;
    bool failed=false;
    CVPixelBufferRef inputs[frames]{};
    CMSampleBufferRef compressed[frames]{};
    VTDecompressionSessionRef session=nullptr;
    explicit Trial(unsigned b):bits(b),format(b==10?kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange:
                                                    kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange){}
    ~Trial(){
        if(session){VTDecompressionSessionInvalidate(session);CFRelease(session);}
        for(auto p:compressed)if(p)CFRelease(p);
        for(auto p:inputs)if(p)CFRelease(p);
    }
    bool pixels(CVPixelBufferRef pb,unsigned i,bool fill){
        if(!pb || CVPixelBufferGetPixelFormatType(pb)!=format ||
           CVPixelBufferGetWidth(pb)!=width || CVPixelBufferGetHeight(pb)!=height ||
           CVPixelBufferGetPlaneCount(pb)!=2)return false;
        CVPixelBufferLockFlags flags=fill?0:kCVPixelBufferLock_ReadOnly;
        if(CVPixelBufferLockBaseAddress(pb,flags))return false;
        bool ok=true;
        for(unsigned p=0;p<2;p++){
            const auto rows=CVPixelBufferGetHeightOfPlane(pb,p),cols=CVPixelBufferGetWidthOfPlane(pb,p);
            if(rows>height || cols>width || !surface(CVPixelBufferGetBaseAddressOfPlane(pb,p),
               CVPixelBufferGetBytesPerRowOfPlane(pb,p),unsigned(rows),unsigned(cols),bits,p,i,fill))ok=false;
        }
        return !CVPixelBufferUnlockBaseAddress(pb,flags) && ok;
    }
    static int save(void *ctx,CMSampleBufferRef sample){
        auto &t=*static_cast<Trial *>(ctx);
        if(t.count>=frames || !sample)return -1;
        CFRetain(sample);
        t.compressed[t.count++]=sample;
        return 0;
    }
    static void decoded(void *ctx,void *,OSStatus status,VTDecodeInfoFlags flags,CVImageBufferRef pb,
                        CMTime pts,CMTime){
        auto &t=*static_cast<Trial *>(ctx);
        std::lock_guard<std::mutex> guard(t.lock);
        if(status || (flags&kVTDecodeInfo_FrameDropped) || !CMTIME_IS_NUMERIC(pts)){
            t.failed=true;return;
        }
        for(unsigned i=0;i<frames;i++){
            if(CMTimeCompare(pts,CMTimeMake(i,fps)))continue;
            if((t.seen&(1u<<i)) || !t.pixels(pb,i,false))t.failed=true;
            else t.seen|=1u<<i;
            return;
        }
        t.failed=true;
    }
    int run(unsigned codec){
        auto attrs=CFDictionaryCreateMutable(nullptr,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
        if(!attrs)return 1;
        auto props=CFDictionaryCreate(nullptr,nullptr,nullptr,0,nullptr,nullptr);
        if(!props){CFRelease(attrs);return 1;}
        CFDictionarySetValue(attrs,kCVPixelBufferIOSurfacePropertiesKey,props);
        CFRelease(props);
        int rc=0;
        for(unsigned i=0;i<frames;i++){
            if(CVPixelBufferCreate(nullptr,width,height,format,attrs,&inputs[i]) || !pixels(inputs[i],i,true)){
                rc=2;break;
            }
        }
        CFRelease(attrs);
        if(rc)return rc;
        X5EncodeReport report{};
        if(X5EncodeFrames(inputs,frames,codec,fps,1,save,this,&report) ||
           report.vtHardware!=1 || report.packets!=frames || count!=frames)return 3;
        auto spec=CFDictionaryCreateMutable(nullptr,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
        auto output=CFDictionaryCreateMutable(nullptr,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
        int32_t value=int32_t(format);
        auto type=CFNumberCreate(nullptr,kCFNumberSInt32Type,&value);
        if(!spec || !output || !type)rc=4;
        else{
            CFDictionarySetValue(spec,kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder,kCFBooleanTrue);
            CFDictionarySetValue(output,kCVPixelBufferPixelFormatTypeKey,type);
            VTDecompressionOutputCallbackRecord cb{decoded,this};
            if(VTDecompressionSessionCreate(nullptr,CMSampleBufferGetFormatDescription(compressed[0]),
                                            spec,output,&cb,&session) || !session)rc=5;
        }
        if(type)CFRelease(type);
        if(output)CFRelease(output);
        if(spec)CFRelease(spec);
        if(rc)return rc;
        for(auto packet:compressed)
            if(VTDecompressionSessionDecodeFrame(session,packet,0,nullptr,nullptr)){rc=6;break;}
        if(VTDecompressionSessionFinishDelayedFrames(session))rc=7;
        if(VTDecompressionSessionWaitForAsynchronousFrames(session))rc=8;
        CFTypeRef hw=nullptr;
        if(VTSessionCopyProperty(session,kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder,
                                 nullptr,&hw) || !hw || !CFEqual(hw,kCFBooleanTrue))rc=9;
        if(hw)CFRelease(hw);
        std::lock_guard<std::mutex> guard(lock);
        if(rc)return rc;
        return failed || seen!=((1u<<frames)-1)?10:0;
    }
};
}
int main(int argc,char **argv){
    if(argc!=2 || std::strcmp(argv[1],"--run-video"))return 2;
    unsigned errors=0;
    for(unsigned i=0;i<3;i++){
        const int code=Trial(i==2?10:8).run(i?X5_HEVC:X5_H264);
        std::printf("{\"profile\":\"%s\",\"stage\":%d,\"verified\":%s}\n",
                    i==0?"h264":i==1?"hevc":"hevc10",code,code?"false":"true");
        errors+=code!=0;
    }
    return errors?1:0;
}
