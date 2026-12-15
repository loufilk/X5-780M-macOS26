// One local asset, no account, UI, network listener or file output.
// Reads compressed samples from AVFoundation; decoding runs in this process.
#import <AVFoundation/AVFoundation.h>
#import "X5Video.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
typedef struct { unsigned count; uint64_t signature; } Probe;
static int frame(void *ctx,CVPixelBufferRef pixel,CMTime pts){
    Probe *probe=(Probe*)ctx;
    if(!pixel || !CMTIME_IS_NUMERIC(pts) || !CVPixelBufferGetWidth(pixel) ||
       !CVPixelBufferGetHeight(pixel)) return -1;
    if(CVPixelBufferLockBaseAddress(pixel,kCVPixelBufferLock_ReadOnly)) return -1;
    const int planar=CVPixelBufferIsPlanar(pixel);
    size_t pitch=planar?CVPixelBufferGetBytesPerRowOfPlane(pixel,0):CVPixelBufferGetBytesPerRow(pixel);
    size_t h=planar?CVPixelBufferGetHeightOfPlane(pixel,0):CVPixelBufferGetHeight(pixel);
    const uint8_t *p=planar?CVPixelBufferGetBaseAddressOfPlane(pixel,0):CVPixelBufferGetBaseAddress(pixel);
    int rc=-1;
    if(p && pitch && h && pitch<=SIZE_MAX/h){
        for(size_t y=0;y<h;y+=16)probe->signature=(probe->signature^p[pitch*y])*1099511628211ull;
        ++probe->count;rc=0;
    }
    CVPixelBufferUnlockBaseAddress(pixel,kCVPixelBufferLock_ReadOnly);
    return rc;
}
static bool syncSample(CMSampleBufferRef sample){
    CFArrayRef info=CMSampleBufferGetSampleAttachmentsArray(sample,false);
    if(!info || !CFArrayGetCount(info)) return true;
    return CFDictionaryGetValue(CFArrayGetValueAtIndex(info,0),kCMSampleAttachmentKey_NotSync)!=kCFBooleanTrue;
}
int main(int argc,const char **argv){
    @autoreleasepool {
        if(argc<2 || argc>3 || (argc==3 && strcmp(argv[2],"--prefer-vcn") && strcmp(argv[2],"--require-vcn"))){
            fprintf(stderr,"usage: X5Movie local-video [--prefer-vcn | --require-vcn]\n");return 2;
        }
        struct stat st;
        if(stat(argv[1],&st) || !S_ISREG(st.st_mode)) return 2;
        NSString *path=[NSString stringWithUTF8String:argv[1]];
        if(!path) return 2;
        unsigned policy=argc==2?X5_SYSTEM:(!strcmp(argv[2],"--require-vcn")?X5_VCN:X5_VCN_THEN_SYSTEM);
        NSURL *url=[NSURL fileURLWithPath:path];
        AVURLAsset *asset=[AVURLAsset URLAssetWithURL:url options:@{AVURLAssetAllowsCellularAccessKey:@NO}];
        __block AVAssetTrack *track=nil;
        dispatch_semaphore_t loaded=dispatch_semaphore_create(0);
        [asset loadTracksWithMediaType:AVMediaTypeVideo completionHandler:^(NSArray<AVAssetTrack *> *tracks,NSError *error){
            if(!error)track=tracks.firstObject;
            dispatch_semaphore_signal(loaded);
        }];
        if(dispatch_semaphore_wait(loaded,dispatch_time(DISPATCH_TIME_NOW,30ll*NSEC_PER_SEC)) || !track) return 3;
        NSError *error=nil;
        AVAssetReader *reader=[[AVAssetReader alloc] initWithAsset:asset error:&error];
        AVAssetReaderTrackOutput *output=[AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:track outputSettings:nil];
        output.alwaysCopiesSampleData=NO;
        if(!reader || ![reader canAddOutput:output]) return 3;
        [reader addOutput:output];
        if(![reader startReading]) return 3;
        CMSampleBufferRef samples[600]={0};
        unsigned n=0,gops=0;size_t size=0;int rc=0;
        Probe digest={0,14695981039346656037ull};
        while(!rc) {
            @autoreleasepool {
                CMSampleBufferRef next=[output copyNextSampleBuffer];
                if(n && (!next || syncSample(next))){
                    X5VideoReport r={};
                    rc=X5DecodeGOP(samples,n,policy,frame,&digest,&r);
                    printf("gop=%u decoder=%s frames=%u vt_hardware=%d vcn_status=%d rc=%d\n",
                       ++gops,r.path==X5_VCN?"VCN":"VideoToolbox",r.frames,r.vtHardware,r.vcnStatus,rc);
                    for(unsigned j=0;j<n;j++) CFRelease(samples[j]);
                    n=0;size=0;
                }
                if(!next)break;
                const size_t bytes=CMSampleBufferGetTotalSampleSize(next);
                if(rc || n==600 || !bytes || bytes>(64u<<20)-size){
                    if(!rc)rc=-1;
                    CFRelease(next);break;
                }
                size+=bytes;samples[n++]=next;
            }
        }
        for(unsigned j=0;j<n;j++) CFRelease(samples[j]);
        if(rc || reader.status!=AVAssetReaderStatusCompleted || !digest.count){
            [reader cancelReading];return 4;
        }
        printf("complete frames=%u sampled_luma=%llx\n",digest.count,(unsigned long long)digest.signature);
        return 0;
    }
}
