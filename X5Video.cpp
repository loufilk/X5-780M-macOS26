#include "X5Video.h"
#include "X5Planes.h"
#include "X5Frame.hpp"
#include <VideoToolbox/VideoToolbox.h>
#include <algorithm>
#include <cerrno>
#include <mutex>
namespace {
struct Delivery {
    X5Output callback;
    void *context;
    X5VideoReport &report;
    std::vector<CMTime> order;
    std::mutex lock;
    CMFormatDescriptionRef source=nullptr;
    int error=0;
    int emit(CVPixelBufferRef buf,CMTime pts) {
        if(error) return error;
        if(!buf || !CMTIME_IS_NUMERIC(pts) || report.frames>=order.size()) return error=-EINVAL;
        ++report.frames; // never replay an already delivered frame
        return error=callback(context,buf,pts);
    }
};
int frame(void *ctx,const x5::Image &src) {
    auto &s=*static_cast<Delivery*>(ctx);
    if(!src.valid() || s.report.frames>=s.order.size()) return -EINVAL;
    const OSType fmt=src.bpc==10?kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange:
                                kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
    CVPixelBufferRef pb=nullptr;
    auto status=CVPixelBufferCreate(nullptr,src.w,src.h,fmt,nullptr,&pb);
    if(status) return status;
    if(s.source){
        const auto attach=[&](CFStringRef srcKey,CFStringRef dstKey){
            CFTypeRef v=CMFormatDescriptionGetExtension(s.source,srcKey);
            if(v && CFGetTypeID(v)==CFStringGetTypeID())
                CVBufferSetAttachment(pb,dstKey,v,kCVAttachmentMode_ShouldPropagate);
        };
        attach(kCMFormatDescriptionExtension_ColorPrimaries,kCVImageBufferColorPrimariesKey);
        attach(kCMFormatDescriptionExtension_TransferFunction,kCVImageBufferTransferFunctionKey);
        attach(kCMFormatDescriptionExtension_YCbCrMatrix,kCVImageBufferYCbCrMatrixKey);
    }
    status=CVPixelBufferLockBaseAddress(pb,0);
    if(!status){
        bool valid=CVPixelBufferGetPlaneCount(pb)==2;
        for(unsigned i=0;i<2 && valid;i++){
            const auto &p=i?src.uv:src.y;
            size_t rows=CVPixelBufferGetHeightOfPlane(pb,i),pitch=CVPixelBufferGetBytesPerRowOfPlane(pb,i);
            valid=x5_yuv_plane(src.w,src.h,src.bpc,i,CVPixelBufferGetWidthOfPlane(pb,i),rows,pitch)
                && rows>=p.rows && p.copy(
                CVPixelBufferGetBaseAddressOfPlane(pb,i),pitch,rows*pitch);
        }
        status=CVPixelBufferUnlockBaseAddress(pb,0);
        if(!valid) status=-EINVAL;
        if(!status) status=s.emit(pb,s.order[s.report.frames]);
    }
    CVPixelBufferRelease(pb);
    return status;
}
int viaVcn(CMSampleBufferRef const *samples,size_t n,CMFormatDescriptionRef fmt,Delivery &s){
    const bool hevc=CMFormatDescriptionGetMediaSubType(fmt)==kCMVideoCodecType_HEVC;
    const auto dim=CMVideoFormatDescriptionGetDimensions(fmt);
    if(dim.width<16 || dim.height<16 || dim.width>1920 || dim.height>1088 ||
       (dim.width|dim.height)&1 || CFEqual(kCFBooleanTrue,CMFormatDescriptionGetExtension(fmt,kCMFormatDescriptionExtension_FullRangeVideo)?:kCFBooleanFalse)) return -ENOTSUP;
    auto ps=[&](size_t idx,const uint8_t **p,size_t *len,size_t *count,int *width){
        return hevc?CMVideoFormatDescriptionGetHEVCParameterSetAtIndex(fmt,idx,p,len,count,width):
                    CMVideoFormatDescriptionGetH264ParameterSetAtIndex(fmt,idx,p,len,count,width);
    };
    std::vector<uint8_t> stream;
    int width=0;size_t count=0;
    if(ps(0,nullptr,nullptr,&count,&width) || !count || count>64) return -EINVAL;
    for(size_t i=0;i<count;i++){
        const uint8_t *p=nullptr; size_t len=0;
        if(ps(i,&p,&len,nullptr,nullptr) || !x5::nal(stream,p,len)) return -EINVAL;
    }
    for(size_t i=0;i<n;i++){
        const auto data=CMSampleBufferGetDataBuffer(samples[i]);
        const size_t len=data?CMBlockBufferGetDataLength(data):0;
        if(!len || len>x5::maxStream-stream.size()) return -EINVAL;
        std::vector<uint8_t> v(len);
        if(CMBlockBufferCopyDataBytes(data,0,len,v.data()) ||
           !x5::annex(stream,v.data(),len,width)) return -EINVAL;
    }
    std::sort(s.order.begin(),s.order.end(),[](CMTime a,CMTime b){return CMTimeCompare(a,b)<0;});
    return x5::submit(hevc,stream,frame,&s,false);
}
void onVT(void *ctx,void*,OSStatus status,VTDecodeInfoFlags flags,CVImageBufferRef image,CMTime pts,CMTime){
    auto &s=*static_cast<Delivery*>(ctx);
    std::lock_guard<std::mutex> guard(s.lock);
    if(s.error) return;
    if(status || !image || flags&kVTDecodeInfo_FrameDropped) s.error=status?status:-EIO;
    else s.emit(image,pts);
}
int viaSystem(CMSampleBufferRef const *samples,size_t n,CMFormatDescriptionRef fmt,Delivery &s){
    VTDecompressionSessionRef session=nullptr;
    VTDecompressionOutputCallbackRecord record{onVT,&s};
    auto spec=CFDictionaryCreateMutable(nullptr,1,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    if(!spec) return -ENOMEM;
    CFDictionarySetValue(spec,kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder,kCFBooleanTrue);
    OSStatus rc=VTDecompressionSessionCreate(nullptr,fmt,spec,nullptr,&record,&session);
    CFRelease(spec);
    if(rc) return rc;
    for(size_t i=0;i<n && !rc;i++){
        rc=VTDecompressionSessionDecodeFrame(session,samples[i],0,nullptr,nullptr);
        std::lock_guard<std::mutex> guard(s.lock);
        if(s.error) rc=s.error;
    }
    if(!rc) rc=VTDecompressionSessionFinishDelayedFrames(session);
    const auto wait=VTDecompressionSessionWaitForAsynchronousFrames(session);
    CFTypeRef value=nullptr;
    if(!VTSessionCopyProperty(session,kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder,nullptr,&value) && value)
        s.report.vtHardware=CFEqual(value,kCFBooleanTrue)?1:0;
    if(value) CFRelease(value);
    VTDecompressionSessionInvalidate(session);
    CFRelease(session);
    return rc?rc:wait?wait:s.error;
}
}
int X5DecodeGOP(CMSampleBufferRef const *samples,size_t n,unsigned policy,
                X5Output out,void *ctx,X5VideoReport *report){
    if(!samples || !n || n>600 || !out || !report || policy>X5_VCN_THEN_SYSTEM || !samples[0]) return -EINVAL;
    *report={0,0,0,-1};
    try {
        const auto fmt=CMSampleBufferGetFormatDescription(samples[0]);
        if(!fmt || CMFormatDescriptionGetMediaType(fmt)!=kCMMediaType_Video) return -EINVAL;
        const auto codec=CMFormatDescriptionGetMediaSubType(fmt);
        if(codec!=kCMVideoCodecType_HEVC && codec!=kCMVideoCodecType_H264) return -ENOTSUP;
        auto attachments=CMSampleBufferGetSampleAttachmentsArray(samples[0],false);
        if(attachments && CFArrayGetCount(attachments)>0){
            auto attrs=static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(attachments,0));
            if(CFDictionaryGetValue(attrs,kCMSampleAttachmentKey_NotSync)==kCFBooleanTrue) return -EINVAL;
        }
        Delivery s{out,ctx,*report};
        s.source=fmt;
        for(size_t i=0;i<n;i++){
            if(!samples[i] || !CMSampleBufferDataIsReady(samples[i]) || CMSampleBufferGetNumSamples(samples[i])!=1 ||
               !CMSampleBufferGetFormatDescription(samples[i]) ||
               !CMFormatDescriptionEqual(fmt,CMSampleBufferGetFormatDescription(samples[i]))) return -EINVAL;
            const auto pts=CMSampleBufferGetPresentationTimeStamp(samples[i]);
            if(!CMTIME_IS_NUMERIC(pts)) return -EINVAL;
            s.order.push_back(pts);
        }
        if(policy!=X5_SYSTEM){
            report->path=X5_VCN;
            report->vcnStatus=viaVcn(samples,n,fmt,s);
            if(!report->vcnStatus && report->frames!=n) report->vcnStatus=-EIO;
            if(!report->vcnStatus || policy==X5_VCN || report->frames || s.error) return report->vcnStatus;
        }
        report->path=X5_SYSTEM;
        const int rc=viaSystem(samples,n,fmt,s);
        return rc?rc:report->frames==n?0:-EIO;
    } catch(...) { return -ENOMEM; }
}
