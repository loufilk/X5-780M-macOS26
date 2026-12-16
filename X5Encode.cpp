#include "X5Video.h"
#include "X5Planes.h"
#include "X5Recycle.hpp"
#include <VideoToolbox/VideoToolbox.h>
#include <cerrno>
#include <mutex>
namespace {
struct Encoder {
    X5Compressed output;
    void *context;
    X5EncodeReport *report;
    size_t expected;
    unsigned fps;
    CMVideoCodecType codec;
    std::mutex lock;
    int error=0;
};
void packet(void *ctx,void *,OSStatus status,VTEncodeInfoFlags flags,CMSampleBufferRef sample){
    Encoder &e=*static_cast<Encoder*>(ctx);
    std::lock_guard<std::mutex> guard(e.lock);
    if(e.error)return;
    if(status || flags&kVTEncodeInfo_FrameDropped || !sample || !CMSampleBufferDataIsReady(sample) ||
       !CMSampleBufferGetDataBuffer(sample) || !CMSampleBufferGetTotalSampleSize(sample)){
        e.error=status?status:-EIO;return;
    }
    const auto fmt=CMSampleBufferGetFormatDescription(sample);
    const auto pts=CMSampleBufferGetPresentationTimeStamp(sample);
    if(e.report->packets>=e.expected || !fmt || CMSampleBufferGetNumSamples(sample)!=1 ||
       CMFormatDescriptionGetMediaSubType(fmt)!=e.codec || !CMTIME_IS_NUMERIC(pts) ||
       CMTimeCompare(pts,CMTimeMake(e.report->packets,e.fps))!=0){
        e.error=-EIO;return;
    }
    ++e.report->packets;
    e.error=e.output(e.context,sample);
}
}
int X5EncodeFrames(CVPixelBufferRef const *images,size_t n,unsigned codec,unsigned fps,
                   unsigned requireHardware,X5Compressed out,void *context,X5EncodeReport *report){
    if(!images || !n || n>600 || !images[0] || !out || !report || codec>X5_HEVC || requireHardware>1)return -EINVAL;
    *report={0,-1};
    const size_t w=CVPixelBufferGetWidth(images[0]),h=CVPixelBufferGetHeight(images[0]);
    const auto fmt=CVPixelBufferGetPixelFormatType(images[0]);
    const bool ten=fmt==kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange;
    if((!ten && fmt!=kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange) || w>3840 || h>2160 ||
       !x5::encodeShape(w,h,n,fps,ten,codec==X5_HEVC))return -ENOTSUP;
    for(size_t i=0;i<n;i++){
        if(!images[i] || CVPixelBufferGetWidth(images[i])!=w || CVPixelBufferGetHeight(images[i])!=h ||
           CVPixelBufferGetPixelFormatType(images[i])!=fmt)return -EINVAL;
        if(CVPixelBufferGetPlaneCount(images[i])!=2)return -EINVAL;
        for(unsigned j=0;j<2;j++)
            if(!x5_yuv_plane(w,h,ten?10:8,j,CVPixelBufferGetWidthOfPlane(images[i],j),
                CVPixelBufferGetHeightOfPlane(images[i],j),CVPixelBufferGetBytesPerRowOfPlane(images[i],j)))return -EINVAL;
    }
    const CMVideoCodecType kind=codec==X5_HEVC?kCMVideoCodecType_HEVC:kCMVideoCodecType_H264;
    Encoder e{out,context,report,n,fps,kind,{}};
    VTCompressionSessionRef session=nullptr;
    auto spec=CFDictionaryCreateMutable(nullptr,1,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    if(!spec)return -ENOMEM;
    CFDictionarySetValue(spec,requireHardware?kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder:
        kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder,kCFBooleanTrue);
    int rc=VTCompressionSessionCreate(nullptr,w,h,codec==X5_HEVC?kCMVideoCodecType_HEVC:kCMVideoCodecType_H264,
        spec,nullptr,nullptr,packet,&e,&session);
    CFRelease(spec);
    if(rc || !session)return rc?rc:-EIO;
    rc=VTSessionSetProperty(session,kVTCompressionPropertyKey_AllowFrameReordering,kCFBooleanFalse);
    if(!rc && ten)rc=VTSessionSetProperty(session,kVTCompressionPropertyKey_ProfileLevel,kVTProfileLevel_HEVC_Main10_AutoLevel);
    if(!rc){
        int rate=(int)fps;
        CFNumberRef number=CFNumberCreate(nullptr,kCFNumberIntType,&rate);
        if(!number)rc=-ENOMEM;
        else{
            rc=VTSessionSetProperty(session,kVTCompressionPropertyKey_ExpectedFrameRate,number);
            CFRelease(number);
        }
    }
    if(!rc)rc=VTCompressionSessionPrepareToEncodeFrames(session);
    for(size_t i=0;!rc && i<n;i++){
        rc=VTCompressionSessionEncodeFrame(session,images[i],CMTimeMake(i,fps),CMTimeMake(1,fps),nullptr,nullptr,nullptr);
        std::lock_guard<std::mutex> guard(e.lock);
        if(!rc)rc=e.error;
    }
    const int drain=VTCompressionSessionCompleteFrames(session,kCMTimeInvalid);
    CFTypeRef value=nullptr;
    if(!VTSessionCopyProperty(session,kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder,nullptr,&value)&&value)
        report->vtHardware=CFEqual(value,kCFBooleanTrue)?1:0;
    if(value)CFRelease(value);
    VTCompressionSessionInvalidate(session);
    CFRelease(session);
    std::lock_guard<std::mutex> guard(e.lock);
    if(rc || drain || e.error)return rc?rc:drain?drain:e.error;
    return report->packets==n && (!requireHardware || report->vtHardware==1)?0:-EIO;
}
