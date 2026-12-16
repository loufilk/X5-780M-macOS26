// Emit route characteristics without personal identifiers or raw registry dumps.
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#import <CoreAudio/CoreAudio.h>
#include "X5Audio.h"
#include <stdlib.h>
#import <AVFoundation/AVFoundation.h>
static int cameras(void){
    // Enumeration only. Do not start a session or request capture access.
    AVCaptureDeviceDiscoverySession *session=[AVCaptureDeviceDiscoverySession
        discoverySessionWithDeviceTypes:@[AVCaptureDeviceTypeBuiltInWideAngleCamera,AVCaptureDeviceTypeExternal]
        mediaType:AVMediaTypeVideo position:AVCaptureDevicePositionUnspecified];
    unsigned connected=0,hd=0,fhd=0;
    for(AVCaptureDevice *dev in session.devices){
        if(!dev.isConnected)continue;
        ++connected;
        bool hasHD=false,hasFHD=false;
        for(AVCaptureDeviceFormat *format in dev.formats){
            CMFormatDescriptionRef info=format.formatDescription;
            if(!info || CMFormatDescriptionGetMediaType(info)!=kCMMediaType_Video)continue;
            CMVideoDimensions size=CMVideoFormatDescriptionGetDimensions(info);
            for(AVFrameRateRange *range in format.videoSupportedFrameRateRanges){
                if(!(range.minFrameRate<=30 && range.maxFrameRate>=30))continue;
                if(size.width>=1280 && size.height>=720)hasHD=true;
                if(size.width>=1920 && size.height>=1080)hasFHD=true;
            }
        }
        hd+=hasHD;fhd+=hasFHD;
    }
    printf("{\"camera_connected\":%u,\"camera_hd30\":%u,\"camera_fhd30\":%u}\n",connected,hd,fhd);
    return connected?0:5;
}
static int endpoint(int input){
    AudioObjectPropertyAddress key={input?kAudioHardwarePropertyDefaultInputDevice:
        kAudioHardwarePropertyDefaultOutputDevice,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
    AudioDeviceID dev=kAudioObjectUnknown;
    UInt32 bytes=sizeof dev,channels=0;Float64 rate=0;
    if(AudioObjectGetPropertyData(kAudioObjectSystemObject,&key,0,NULL,&bytes,&dev) ||
        dev==kAudioObjectUnknown || bytes!=sizeof dev)return 0;
    UInt32 transport=0;
    key.mSelector=kAudioDevicePropertyTransportType;
    bytes=sizeof transport;
    if(AudioObjectGetPropertyData(dev,&key,0,NULL,&bytes,&transport) || bytes!=sizeof transport)transport=0;
    const char *route="unknown";
    switch(transport){
        case kAudioDeviceTransportTypeBluetooth: route="bluetooth";break;
        case kAudioDeviceTransportTypeBluetoothLE: route="bluetooth_le";break;
        case kAudioDeviceTransportTypeBuiltIn: route="internal";break;
        case kAudioDeviceTransportTypeUSB: route="usb";break;
        case kAudioDeviceTransportTypeHDMI: route="hdmi";break;
        case kAudioDeviceTransportTypeDisplayPort: route="displayport";break;
        default:break;
    }
    key.mSelector=kAudioDevicePropertyNominalSampleRate;
    bytes=sizeof rate;
    if(AudioObjectGetPropertyData(dev,&key,0,NULL,&bytes,&rate) || bytes!=sizeof rate)return 0;
    key.mSelector=kAudioDevicePropertyStreamConfiguration;
    key.mScope=input?kAudioDevicePropertyScopeInput:kAudioDevicePropertyScopeOutput;
    const size_t prefix=offsetof(AudioBufferList,mBuffers);
    if(AudioObjectGetPropertyDataSize(dev,&key,0,NULL,&bytes) || bytes<prefix || bytes>65536)return 0;
    const UInt32 capacity=bytes;
    AudioBufferList *list=calloc(1,bytes);
    if(!list)return 0;
    if(!AudioObjectGetPropertyData(dev,&key,0,NULL,&bytes,list) && bytes<=capacity && bytes>=prefix &&
       x5_channels(list->mNumberBuffers,bytes,prefix,sizeof(AudioBuffer))){
        for(UInt32 i=0;i<list->mNumberBuffers;i++){
            UInt32 n=list->mBuffers[i].mNumberChannels;
            if(n>UINT32_MAX-channels){channels=0;break;}
            channels+=n;
        }
    }
    free(list);
    if(!channels || !x5_audio_rate(rate))return 0;
    printf("{\"audio\":\"%s\",\"channels\":%u,\"nominal_hz\":%u,\"route\":\"%s\"}\n",input?"input":"output",
        (unsigned)channels,x5_audio_rate(rate),route);
    return 1;
}
static unsigned number(io_registry_entry_t e,CFStringRef key){
    id value=CFBridgingRelease(IORegistryEntryCreateCFProperty(e,key,kCFAllocatorDefault,0));
    if([value isKindOfClass:NSNumber.class])return [value unsignedIntValue];
    if([value isKindOfClass:NSData.class] && ([value length]==4 || [value length]==2)){
        unsigned x=0;
        [value getBytes:&x length:[value length]];
        return x;
    }
    return UINT32_MAX;
}
#import <Metal/Metal.h>
#include "X5Readback.h"
#include "X5RegistryIO.h"
static bool x5Physical(uint64_t rid,uint64_t expected){
    if(!rid)return false;
    CFMutableDictionaryRef match=IORegistryEntryIDMatching(rid);
    if(!match)return false;
    io_registry_entry_t e=IOServiceGetMatchingService(kIOMainPortDefault,match);
    for(unsigned depth=0;e && depth<12;depth++){
        if(IOObjectConformsTo(e,"IOPCIDevice")){
            uint64_t id=0;
            int exact=x5_board(e,&id) && (!expected || id==expected);
            IOObjectRelease(e);
            return exact;
        }
        io_registry_entry_t next=IO_OBJECT_NULL;
        kern_return_t rc=IORegistryEntryGetParentEntry(e,kIOServicePlane,&next);
        IOObjectRelease(e);
        if(rc)return false;
        e=next;
    }
    if(e)IOObjectRelease(e);
    return false;
}
#include "X5Vbl.h"
#include <sys/sysctl.h>
#include <time.h>
static bool counter(const char *name,uint64_t *v){
    size_t bytes=sizeof *v;
    return !sysctlbyname(name,v,&bytes,NULL,0) && bytes==sizeof *v && *v<=INT64_MAX;
}
static bool sampleVbl(X5Vbl *s){
    for(unsigned i=0;i<8;i++){
        uint64_t end=0;
        if(!counter("debug.phxfb_vbl_n",&s->ticks) ||
           !counter("debug.phxfb_timer_skips",&s->timer) ||
           !counter("debug.phxfb_service_skips",&s->service) ||
           !counter("debug.phxfb_vbl_late_us_sum",&s->late_us) ||
           !counter("debug.phxfb_vbl_n",&end))return false;
        s->ns=clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
        if(s->ns && s->ticks==end)return true;
    }
    return false;
}
// Compare published timing and delivery. Never program OTG or rearm a timer.
#include <errno.h>
static bool primaryClock(X5PanelClock *out){
    io_iterator_t it=IO_OBJECT_NULL;
    CFMutableDictionaryRef match=IOServiceMatching("PhxAMDFB");
    if(!match || IOServiceGetMatchingServices(kIOMainPortDefault,match,&it))return false;
    unsigned seen=0;
    bool ok=false;
    X5PanelClock s={0};
    for(io_object_t fb;(fb=IOIteratorNext(it));){
        ++seen;
        ok=!IORegistryEntryGetRegistryEntryID(fb,&s.entry) && x5Physical(s.entry,0) &&
            x5_number(fb,CFSTR("PhxFBWidth"),&s.width) && x5_number(fb,CFSTR("PhxFBHeight"),&s.height) &&
            x5_number(fb,CFSTR("PhxFBHTotal"),&s.ht) && x5_number(fb,CFSTR("PhxFBVTotal"),&s.vt) &&
            x5_number(fb,CFSTR("PhxFBRefreshMilliHz"),&s.mhz);
        IOObjectRelease(fb);
    }
    ok=ok && seen==1 && IOIteratorIsValid(it);
    IOObjectRelease(it);
    if(!ok)return false;
    // nullarc #59 optionally exposes this readback on newer builds.
    uint32_t value=0;
    size_t length=sizeof value;
    if(!sysctlbyname("debug.phxfb_refresh_mhz",&value,&length,NULL,0)){
        if(length!=sizeof value || !value)return false;
        s.reported=value;
    }else if(errno!=ENOENT)return false;
    *out=s;
    return true;
}
static int primarySchedule(void){
    X5PanelClock before,after;
    X5Vbl a,b,d;
    if(!primaryClock(&before) || !sampleVbl(&a))return 12;
    if(sleep(2) || !sampleVbl(&b) || !primaryClock(&after) || !x5_vbl_delta(a,b,&d))return 13;
    uint64_t mhz=0;
    const int result=x5_panel_interval(before,after,d,&mhz);
    if(!result)return 14;
    printf("{\"mode\":\"panel-clock\",\"published_millihz\":%llu,\"driver_readback\":%s,"
           "\"callback_millihz\":%llu,\"ticks\":%llu,\"timer_skips\":%llu,\"service_skips\":%llu,"
           "\"callback_matches\":%s,\"physical_fps_measured\":false}\n",
           before.mhz,before.reported?"true":"false",mhz,d.ticks,d.timer,d.service,result>0?"true":"false");
    return result>0?0:15;
}

static int schedule(void){
    X5Vbl a,b,d;
    if(!sampleVbl(&a))return 12;
    if(sleep(2) || !sampleVbl(&b) || !x5_vbl_delta(a,b,&d))return 13;
    printf("{\"ns\":%llu,\"software_ticks\":%llu,\"timer_skips\":%llu,\"service_skips\":%llu,\"late_us\":%llu}\n",
        d.ns,d.ticks,d.timer,d.service,d.late_us);
    return d.ticks?0:14;
}
#include <CommonCrypto/CommonDigest.h>
static bool x5Precompiled=false;
static id<MTLLibrary> x5Prebuilt(id<MTLDevice> gpu){
    NSString *root=NSBundle.mainBundle.executablePath.stringByDeletingLastPathComponent;
    if(!root)return nil;
    NSString *path=[root stringByAppendingPathComponent:@"probe.metallib"];
    NSData *data=[NSData dataWithContentsOfFile:path];
    if(data.length!=10459)return nil;
    const uint8_t expected[CC_SHA256_DIGEST_LENGTH]={
        0xae,0x0f,0xa0,0x12,0xa5,0xb0,0x91,0x7e,0xbc,0xfe,0xe1,0x7a,0x5c,0x5d,0x46,0x7e,
        0x94,0xc8,0xf0,0xde,0xa7,0xc6,0x2d,0x45,0xc5,0x8e,0x03,0x3a,0xbc,0x6e,0xab,0x58
    };
    unsigned char result[CC_SHA256_DIGEST_LENGTH];
    if(!CC_SHA256(data.bytes,(CC_LONG)data.length,result) || memcmp(expected,result,sizeof result))return nil;
    dispatch_data_t copy=dispatch_data_create(data.bytes,data.length,NULL,DISPATCH_DATA_DESTRUCTOR_DEFAULT);
    if(!copy)return nil;
    NSError *err=nil;
    return [gpu newLibraryWithData:copy error:&err];
}
static id<MTLLibrary> x5Library(id<MTLDevice> gpu){
    if(x5Precompiled)return x5Prebuilt(gpu);
    NSString *msl=@"#include <metal_stdlib>\n"
        "using namespace metal;\n"
        "struct X5Varying { float4 position [[position]]; uint frame [[flat]]; };\n"
        "vertex X5Varying x5v(uint i [[vertex_id]]){\n"
        "    float2 v[3]={float2(-1,-1),float2(3,-1),float2(-1,3)};\n"
        "    return X5Varying{float4(v[i%3u],0,1),i/3u};\n"
        "}\n"
        "fragment float4 x5f(X5Varying vin [[stage_in]]){\n"
        "    uint k=vin.frame;\n"
        "    uint2 xy=uint2(vin.position.xy);\n"
        "    uint3 rgb=uint3(xy.x+17u*k,xy.y+31u*k,(xy.x^xy.y)+13u*k)&255u;\n"
        "    return float4(float3(rgb)/255.0f,1.0f);\n"
        "}\n"
        "kernel void x5c(device uint2 *out [[buffer(0)]],uint i [[thread_position_in_grid]],\n"
        "                 uint width [[threads_per_simdgroup]]){\n"
        "    out[i]=uint2((i*1664525u+1013904223u)^(i>>3),width);\n"
        "}\n";
    NSError *err=nil;
    id<MTLLibrary> lib=[gpu newLibraryWithSource:msl options:nil error:&err];
    return lib;
}
static id<MTLRenderPipelineState> x5Pipeline(id<MTLDevice> gpu){
    id<MTLLibrary> lib=x5Library(gpu);
    if(!lib)return nil;
    NSError *err=nil;
    MTLRenderPipelineDescriptor *p=[MTLRenderPipelineDescriptor new];
    p.vertexFunction=[lib newFunctionWithName:@"x5v"];
    p.fragmentFunction=[lib newFunctionWithName:@"x5f"];
    if(!p.vertexFunction || !p.fragmentFunction)return nil;
    p.colorAttachments[0].pixelFormat=MTLPixelFormatBGRA8Unorm;
    return [gpu newRenderPipelineStateWithDescriptor:p error:&err];
}
#include "X5Progress.h"
#include "X5Provider.h"
typedef void (*X5ReadCommands)(uint64_t *,uint64_t *,uint64_t *);
static X5ReadCommands x5Read;
static X5Commands x5Origin,x5Recent;
static X5Commands x5Sample(X5ReadCommands fn){
    X5Commands a={0};
    fn(&a.begun,&a.submitted,&a.abandoned);
    return a;
}
typedef int (*X5Meter)(uint64_t *,uint32_t);
static X5Meter x5Meter,x5Failures,x5Identity;
static uint64_t x5Pinned[X5_BIND_LEN];
static bool x5NoRefusals(X5Meter fn){
    uint64_t counters[4]={0};
    if(!fn || fn(counters,4))return false;
    if(x5_no_refusals(counters,4))return true;
    for(unsigned i=0;i<4;i++)if(counters[i])
        fprintf(stderr,"X5 command refusal class=%u count=%u last=%d\n",i+1,
                (unsigned)(counters[i]>>32),(int32_t)counters[i]);
    return false;
}
static uint64_t x5First[X5_PROGRESS_LEN],x5Last[X5_PROGRESS_LEN];
static unsigned x5Verified;
static int x5Complete(id<MTLCommandBuffer> cb){
    if(!cb)return 8;
    dispatch_semaphore_t done=dispatch_semaphore_create(0);
    if(!done)return 8;
    [cb addCompletedHandler:^(id<MTLCommandBuffer> completed){dispatch_semaphore_signal(done);}];
    uint64_t start[X5_PROGRESS_LEN]={0},end[X5_PROGRESS_LEN]={0};
    X5Commands before={0};
    if(x5Meter){
        if(!x5NoRefusals(x5Failures))return 25;
        if(!x5Read || x5Meter(start,X5_PROGRESS_LEN) || !x5_progress_follows(x5Last,start))return 22;
        before=x5Sample(x5Read);
        if(!x5_commands_follow(x5Recent,before))return 24;
    }
    [cb commit];
    if(dispatch_semaphore_wait(done,dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC)))return 9;
    if(cb.status!=MTLCommandBufferStatusCompleted || cb.error)return 10;
    if(x5Meter){
        X5Commands after=x5Sample(x5Read);
        if(!x5_one_submit(before,after))return 24;
        if(!x5NoRefusals(x5Failures))return 25;
        if(x5Meter(end,X5_PROGRESS_LEN) || !x5_progress_proves(start,end,2))return 23;
        x5Recent=after;
        memcpy(x5Last,end,sizeof x5Last);
        ++x5Verified;
    }
    return 0;
}
static int x5Compute(id<MTLDevice> gpu){
    id<MTLLibrary> lib=x5Library(gpu);
    id<MTLFunction> fn=[lib newFunctionWithName:@"x5c"];
    if(!fn)return 17;
    NSError *err=nil;
    id<MTLComputePipelineState> state=[gpu newComputePipelineStateWithFunction:fn error:&err];
    if(!state || err || state.maxTotalThreadsPerThreadgroup<128)return 18;
    NSUInteger width=state.threadExecutionWidth;
    if(width!=32 && width!=64)return 19;
    enum { threads=8192,bytes=2*threads*sizeof(uint32_t) };
    id<MTLCommandQueue> queue=[gpu newCommandQueue];
    id<MTLBuffer> buf=[gpu newBufferWithLength:bytes options:MTLResourceStorageModeShared];
    if(!queue || !buf.contents || buf.length<bytes)return 7;
    memset(buf.contents,0xa5,bytes);
    id<MTLCommandBuffer> cb=[queue commandBuffer];
    id<MTLComputeCommandEncoder> enc=[cb computeCommandEncoder];
    if(!enc)return 8;
    [enc setComputePipelineState:state];
    [enc setBuffer:buf offset:0 atIndex:0];
    [enc dispatchThreadgroups:MTLSizeMake(threads/128,1,1) threadsPerThreadgroup:MTLSizeMake(128,1,1)];
    [enc endEncoding];
    int rc=x5Complete(cb);
    if(rc)return rc;
    if(!x5_compute(buf.contents,bytes,threads,(unsigned)width))return 20;
    printf("{\"metal_compute\":8192,\"metal_simd\":%u}\n",(unsigned)width);
    return 0;
}
#include <dlfcn.h>
#include <limits.h>
#include <objc/runtime.h>
// A standalone syntax-check build has no associated images and cannot qualify
// an arbitrary installed provider. The assembly step supplies both digests.
#ifndef X5_PLUGIN_SHA
#define X5_PLUGIN_SHA "0000000000000000000000000000000000000000000000000000000000000000"
#endif
#ifndef X5_RADV_SHA
#define X5_RADV_SHA "0000000000000000000000000000000000000000000000000000000000000000"
#endif
static bool x5Image(const char *path,const char *expected){
    NSString *name=[NSString stringWithUTF8String:path];
    if(!name || !expected || strlen(expected)!=64)return false;
    NSDictionary *attr=[[NSFileManager defaultManager] attributesOfItemAtPath:name error:nil];
    const unsigned long long n=[attr[NSFileSize] unsignedLongLongValue];
    if(!n || n>(128u<<20) || ![attr[NSFileType] isEqual:NSFileTypeRegular])return false;
    NSData *data=[NSData dataWithContentsOfFile:name];
    if(data.length!=n)return false;
    uint8_t bytes[CC_SHA256_DIGEST_LENGTH];
    if(!CC_SHA256(data.bytes,(CC_LONG)n,bytes))return false;
    char hex[65]={0};
    for(unsigned i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",(unsigned)bytes[i]);
    return !strcmp(expected,hex);
}
static bool x5Provider(id<MTLDevice> gpu){
    char plugin[PATH_MAX],expected[PATH_MAX],image[PATH_MAX];
    const char *owner=class_getImageName(object_getClass(gpu));
    if(!owner || !realpath(owner,plugin) || !x5_sibling(plugin,expected,sizeof expected))return false;
    if(!realpath(expected,image) || strcmp(image,expected) ||
        !x5Image(plugin,X5_PLUGIN_SHA) || !x5Image(image,X5_RADV_SHA))return false;
    void *lib=dlopen(expected,RTLD_NOLOAD|RTLD_NOW|RTLD_LOCAL|RTLD_FIRST);
    if(!lib)return false;
    void *symbol=dlsym(lib,"x5_radv_contract_v1");
    Dl_info info={0};
    typedef uint64_t (*Contract)(void);
    bool matched=symbol && dladdr(symbol,&info) && info.dli_fname &&
        realpath(info.dli_fname,image) && !strcmp(expected,image) && ((Contract)symbol)()==X5_RADV_COOKIE;
    dlclose(lib);
    return matched;
}
static void *x5Attach(id<MTLDevice> gpu){
    const char *owner=class_getImageName(object_getClass(gpu));
    char path[PATH_MAX],resolved[PATH_MAX];
    if(!owner || !realpath(owner,path))return NULL;
    void *handle=dlopen(path,RTLD_NOLOAD|RTLD_NOW|RTLD_LOCAL|RTLD_FIRST);
    if(!handle)return NULL;
    Dl_info info={0};
    void *symbol=dlsym(handle,"x5_metal_progress_v1");
    uint64_t a[X5_PROGRESS_LEN]={0};
    if(!symbol || !dladdr(symbol,&info) || !info.dli_fname || !realpath(info.dli_fname,resolved) ||
       strcmp(path,resolved) || ((X5Meter)symbol)(a,X5_PROGRESS_LEN) || !x5_progress_valid(a)){
        dlclose(handle);
        return NULL;
    }
    void *identity=dlsym(handle,"x5_metal_binding_v1");
    uint64_t current[X5_BIND_LEN]={0};
    if(!identity || !dladdr(identity,&info) || !info.dli_fname || !realpath(info.dli_fname,resolved) ||
       strcmp(path,resolved) || ((X5Meter)identity)(current,X5_BIND_LEN) ||
       !x5_sample(x5Pinned,current,a) || !x5Physical(gpu.registryID,x5Pinned[X5_B_PARENT])){
        dlclose(handle);return NULL;
    }
    void *account=dlsym(handle,"nvmtl_vk_cmd_counts");
    if(!account || !dladdr(account,&info) || !info.dli_fname || !realpath(info.dli_fname,resolved) ||
       strcmp(path,resolved)){
        dlclose(handle);
        return NULL;
    }
    void *failures=dlsym(handle,"x5_metal_refusals_v1");
    if(!failures || !dladdr(failures,&info) || !info.dli_fname || !realpath(info.dli_fname,resolved) ||
       strcmp(path,resolved) || !x5NoRefusals((X5Meter)failures)){
        dlclose(handle);
        return NULL;
    }
    x5Origin=x5Recent=x5Sample((X5ReadCommands)account);
    if(!x5_commands_valid(x5Origin)){
        dlclose(handle);
        return NULL;
    }
    x5Read=(X5ReadCommands)account;
    x5Failures=(X5Meter)failures;
    x5Meter=(X5Meter)symbol;x5Identity=(X5Meter)identity;
    memcpy(x5First,a,sizeof x5First);memcpy(x5Last,a,sizeof x5Last);x5Verified=0;
    return handle;
}
static int x5Render(id<MTLDevice> gpu,bool draw);
#include "X5BlitTrial.h"
static int x5BlitTrial(id<MTLDevice> gpu){
    const MTLPixelFormat formats[4]={MTLPixelFormatRGBA8Unorm,MTLPixelFormatBC7_RGBAUnorm,
        MTLPixelFormatDepth32Float_Stencil8,MTLPixelFormatDepth32Float_Stencil8};
    id<MTLCommandQueue> q=[gpu newCommandQueue];
    if(!q)return 7;
    unsigned payload=0;
    for(unsigned n=0;n<4;n++)@autoreleasepool{
        const X5BlitCase test=x5_blit_case(n);
        MTLTextureDescriptor *d=[MTLTextureDescriptor new];
        d.textureType=n?MTLTextureType2DArray:MTLTextureType3D;
        d.pixelFormat=formats[n];
        d.storageMode=MTLStorageModePrivate;
        d.usage=MTLTextureUsageShaderRead;
        d.width=27;d.height=23;d.depth=n?1:9;d.arrayLength=n?4:1;d.mipmapLevelCount=2;
        id<MTLTexture> t=[gpu newTextureWithDescriptor:d];
        id<MTLBuffer> b=[gpu newBufferWithLength:X5_BLIT_LENGTH options:MTLResourceStorageModeShared];
        if(!t || t.width!=27 || t.height!=23 || t.depth!=d.depth || t.arrayLength!=d.arrayLength ||
           t.pixelFormat!=formats[n] || t.textureType!=d.textureType || t.mipmapLevelCount!=2 ||
           !b.contents || b.length!=X5_BLIT_LENGTH)return 29;
        payload+=x5_blit_pattern(b.contents,b.length,n,0);
        const MTLBlitOption opt=n==2?MTLBlitOptionDepthFromDepthStencil:
            n==3?MTLBlitOptionStencilFromDepthStencil:MTLBlitOptionNone;
        id<MTLCommandBuffer> cb=[q commandBuffer];
        id<MTLBlitCommandEncoder> enc=[cb blitCommandEncoder];
        if(!enc)return 8;
        const NSUInteger input=test.inRows*test.inPitch,output=test.outRows*test.outPitch;
        const MTLSize size=MTLSizeMake(13,11,n?1:3);
        const MTLOrigin origin=MTLOriginMake(0,0,n?0:1);
        // One volume request or three array slices. Use separate source and
        // destination pitches so the reverse transfer cannot reuse the upload.
        for(unsigned z=0;z<(n?3u:1u);z++)
            [enc copyFromBuffer:b sourceOffset:X5_BLIT_INPUT+z*input sourceBytesPerRow:test.inPitch
                sourceBytesPerImage:n?0:input sourceSize:size toTexture:t destinationSlice:n?z+1:0
                destinationLevel:1 destinationOrigin:origin options:opt];
        for(unsigned z=0;z<(n?3u:1u);z++)
            [enc copyFromTexture:t sourceSlice:n?z+1:0 sourceLevel:1 sourceOrigin:origin sourceSize:size
                toBuffer:b destinationOffset:X5_BLIT_OUTPUT+z*output destinationBytesPerRow:test.outPitch
                destinationBytesPerImage:n?0:output options:opt];
        [enc endEncoding];
        const int rc=x5Complete(cb);
        if(rc)return rc;
        if(!x5_blit_matches(b.contents,b.length,n)){
            fprintf(stderr,"Metal blit case %u failed byte comparison\n",n);
            return 30;
        }
    }
    if(payload!=4437 || x5Verified!=4)return 31;
    printf("{\"target\":\"X5HP4NAG\",\"metal_planes\":4,\"payload\":%u,\"preserved\":%u}\n",
        payload,4*X5_BLIT_LENGTH-payload);
    return 0;
}
#include "native/X5EdgeProof.h"
static int x5Edges(id<MTLDevice> gpu){
    NSError *err=nil;
    NSString *program=[NSString stringWithUTF8String:x5_edge_source];
    id<MTLLibrary> lib=[gpu newLibraryWithSource:program options:nil error:&err];
    if(!lib || err)return 17;
    id<MTLFunction> fn=[lib newFunctionWithName:@"x5edge"];
    if(!fn)return 17;
    id<MTLComputePipelineState> state=[gpu newComputePipelineStateWithFunction:fn error:&err];
    if(!state || err || state.maxTotalThreadsPerThreadgroup<90)return 18;
    id<MTLCommandQueue> queue=[gpu newCommandQueue];
    if(!queue)return 7;
    unsigned positions=0;
    X5EdgeProof proof={0};
    for(unsigned i=0;i<X5_EDGE_N;i++)@autoreleasepool {
        const X5EdgeShape *s=&x5_edge_shapes[i];
        id<MTLBuffer> data=[gpu newBufferWithLength:X5_EDGE_BYTES options:MTLResourceStorageModeShared];
        if(!data || !data.contents || data.length<X5_EDGE_BYTES)return 7;
        memset(data.contents,0xa5,X5_EDGE_BYTES);
        id<MTLCommandBuffer> cb=[queue commandBuffer];
        id<MTLComputeCommandEncoder> enc=[cb computeCommandEncoder];
        if(!enc)return 8;
        [enc setComputePipelineState:state];
        [enc setBuffer:data offset:0 atIndex:0];
        [enc dispatchThreads:MTLSizeMake(s->grid[0],s->grid[1],s->grid[2])
                threadsPerThreadgroup:MTLSizeMake(s->local[0],s->local[1],s->local[2])];
        [enc endEncoding];
        int rc=x5Complete(cb);
        if(rc)return rc;
        if(!x5_edge_record(&proof,data.contents,X5_EDGE_BYTES,i))return 29;
        positions+=s->grid[0]*s->grid[1]*s->grid[2];
    }
    if(positions!=9641 || proof.count!=X5_EDGE_N)return 29;
    printf("{\"metal_3d_grids\":%u,\"positions\":%u,\"checked_bytes\":%u,\"grid_sha256\":[%s]}\n",
           X5_EDGE_N,positions,X5_EDGE_N*X5_EDGE_BYTES,proof.items);
    return 0;
}
#include "native/X5Relay.h"
static id<MTLComputePipelineState> x5IndirectPipeline(id<MTLDevice> gpu,const char *source,NSString *kernel){
    NSError *error=nil;
    id<MTLLibrary> lib=[gpu newLibraryWithSource:[NSString stringWithUTF8String:source] options:nil error:&error];
    if(error || !lib)return nil;
    id<MTLFunction> fn=[lib newFunctionWithName:kernel];
    if(!fn)return nil;
    id<MTLComputePipelineState> p=[gpu newComputePipelineStateWithFunction:fn error:&error];
    return error?nil:p;
}
static int x5MetalRelay(id<MTLDevice> gpu){
    id<MTLComputePipelineState> producer=x5IndirectPipeline(gpu,x5_relay_source,@"x5relay");
    id<MTLComputePipelineState> consumer=x5IndirectPipeline(gpu,x5_edge_source,@"x5edge");
    if(!producer || !consumer || producer.maxTotalThreadsPerThreadgroup<8 ||
       consumer.maxTotalThreadsPerThreadgroup<90)return 18;
    id<MTLCommandQueue> queue=[gpu newCommandQueue];
    if(!queue)return 7;
    unsigned positions=0;
    X5EdgeProof proof={0};
    for(unsigned i=0;i<X5_EDGE_N;i++)@autoreleasepool {
        X5EdgeShape shape={0};
        size_t offset=0;
        if(!x5_uniform(i,&shape,&offset))return 29;
        id<MTLBuffer> data=[gpu newBufferWithLength:X5_UNIFORM_BYTES options:MTLResourceStorageModeShared];
        if(!data || !data.contents || data.length<X5_UNIFORM_BYTES)return 7;
        memset(data.contents,0xa5,X5_UNIFORM_BYTES);
        if(!x5_relay_seed(data.contents,X5_UNIFORM_BYTES,i))return 29;
        id<MTLCommandBuffer> cb=[queue commandBuffer];
        id<MTLComputeCommandEncoder> enc=[cb computeCommandEncoder];
        if(!enc)return 8;
        [enc setComputePipelineState:producer];
        [enc setBuffer:data offset:0 atIndex:0];
        [enc dispatchThreadgroups:MTLSizeMake(1,1,1) threadsPerThreadgroup:MTLSizeMake(8,1,1)];
        [enc memoryBarrierWithScope:MTLBarrierScopeBuffers];
        [enc setComputePipelineState:consumer];
        [enc setBuffer:data offset:0 atIndex:0];
        [enc dispatchThreadgroupsWithIndirectBuffer:data indirectBufferOffset:offset
                threadsPerThreadgroup:MTLSizeMake(shape.local[0],shape.local[1],shape.local[2])];
        [enc endEncoding];
        int rc=x5Complete(cb);
        if(rc)return rc;
        if(!x5_relay_guards(data.contents,X5_UNIFORM_BYTES,i) ||
           !x5_shape_record(&proof,data.contents,X5_EDGE_BYTES,i,&shape))return 29;
        positions+=shape.grid[0]*shape.grid[1]*shape.grid[2];
    }
    if(positions!=5079 || proof.count!=X5_EDGE_N)return 29;
    printf("{\"metal_indirect\":%u,\"positions\":%u,\"checked_bytes\":%u,"
           "\"producer_records\":%u,\"grid_sha256\":[%s]}\n",proof.count,positions,
           X5_EDGE_N*X5_UNIFORM_BYTES,X5_EDGE_N*X5_RELAY_RECORDS,proof.items);
    return 0;
}
typedef enum { X5Clear,X5Draw,X5Compute,X5Native,X5Volumes,X5Edges,X5Relay } X5ModeProbe;
static int graphics(X5ModeProbe mode){
    id<MTLDevice> gpu=nil;
    for(id<MTLDevice> dev in MTLCopyAllDevices()){
        if(!x5Physical(dev.registryID,0))continue;
        if(gpu)return 6;
        gpu=dev;
    }
    if(!gpu)return 6;
    if(mode==X5Compute)return x5Compute(gpu);
    if(mode!=X5Native && mode!=X5Volumes && mode!=X5Edges && mode!=X5Relay)return x5Render(gpu,mode==X5Draw);
    // Check the already loaded sibling before and after using the same device.
    id<MTLCommandQueue> bootstrap=[gpu newCommandQueue];
    if(!bootstrap || !x5Provider(gpu))return 21;
    void *handle=x5Attach(gpu);
    if(!handle)return 22;
    const bool volume=mode==X5Volumes;
    const bool edges=mode==X5Edges;
    const bool relay=mode==X5Relay;
    int rc=relay?x5MetalRelay(gpu):edges?x5Edges(gpu):volume?x5BlitTrial(gpu):x5Compute(gpu);
    if(!rc && mode==X5Native)rc=x5Render(gpu,false);
    if(!rc && mode==X5Native)rc=x5Render(gpu,true);
    if(!x5NoRefusals(x5Failures) && !rc)rc=25;
    uint64_t current[X5_BIND_LEN]={0};
    if(!rc && (!x5Identity || x5Identity(current,X5_BIND_LEN) || !x5_binding_same(x5Pinned,current) ||
       !x5Physical(gpu.registryID,current[X5_B_PARENT])))rc=28;
    x5Meter=NULL;x5Read=NULL;x5Failures=NULL;x5Identity=NULL;
    dlclose(handle);
    if(rc)return rc;
    if(!x5Provider(gpu) || x5Verified!=((edges || relay)?X5_EDGE_N:volume?4u:33u))return 21;
    uint64_t accepted=x5Recent.submitted-x5Origin.submitted;
    if(accepted<x5Verified || accepted>x5Last[X5_P_GFX]-x5First[X5_P_GFX])return 24;
    printf("{\"target\":\"X5HP4NAG\",\"paired_radv\":true,\"verified_buffers\":%u,"
           "\"service\":%llu,\"parent\":%llu,\"cu\":%llu,\"rb\":%llu,\"epoch\":%llu,\"start\":%llu,\"submitted\":%llu,\"retired\":%llu,"
           "\"graphics\":%llu,\"compute\":%llu,\"plugin_submissions\":%llu,\"refusals\":0,\"precompiled\":%s}\n",
           x5Verified,x5Pinned[X5_B_SERVICE],x5Pinned[X5_B_PARENT],x5Pinned[X5_B_CU],x5Pinned[X5_B_RB],
           x5Last[X5_P_EPOCH],x5First[X5_P_SUBMIT],x5Last[X5_P_SUBMIT],x5Last[X5_P_RETIRED],
           x5Last[X5_P_GFX]-x5First[X5_P_GFX],x5Last[X5_P_COMPUTE]-x5First[X5_P_COMPUTE],
           accepted,x5Precompiled?"true":"false");
    return 0;
}
static int x5Render(id<MTLDevice> gpu,bool draw){
    id<MTLRenderPipelineState> pipeline=draw?x5Pipeline(gpu):nil;
    if(draw && !pipeline)return 15;
    enum {width=X5_WIDTH,height=X5_HEIGHT,pitch=X5_STRIDE,bytes=X5_BYTES};
    unsigned shaded=0,guards=0,returned=0;
    id<MTLCommandQueue> queue=[gpu newCommandQueue];
    MTLTextureDescriptor *desc=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
        width:width height:height mipmapped:NO];
    desc.storageMode=MTLStorageModePrivate;
    desc.usage=MTLTextureUsageRenderTarget|MTLTextureUsageShaderRead;
    id<MTLTexture> tex=[gpu newTextureWithDescriptor:desc];
    id<MTLBuffer> buf=[gpu newBufferWithLength:3*bytes options:MTLResourceStorageModeShared];
    if(!queue || !tex || !buf.contents || buf.length<3*bytes)return 7;
    for(unsigned i=0;i<16;i++)@autoreleasepool{
        memset(buf.contents,0xa5,3*bytes);
        uint8_t *input=(uint8_t *)buf.contents+bytes;
        x5_seed_upload(input,(draw?16:0)+i);
        const int red=i&1;
        MTLRenderPassDescriptor *pass=[MTLRenderPassDescriptor renderPassDescriptor];
        pass.colorAttachments[0].texture=tex;
        pass.colorAttachments[0].loadAction=MTLLoadActionClear;
        pass.colorAttachments[0].storeAction=MTLStoreActionStore;
        pass.colorAttachments[0].clearColor=MTLClearColorMake(red,0,!red,1);
        id<MTLCommandBuffer> cb=[queue commandBuffer];
        id<MTLRenderCommandEncoder> render=[cb renderCommandEncoderWithDescriptor:pass];
        if(!render)return 8;
        uint32_t frame=16+i;
        if(draw){
            [render setRenderPipelineState:pipeline];
            [render setViewport:(MTLViewport){0,0,width,height,0,1}];
            const X5Clip clip=x5_clip(frame);
            [render setScissorRect:(MTLScissorRect){clip.x,clip.y,clip.w,clip.h}];
            [render drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:frame*3 vertexCount:3];
        }
        [render endEncoding];
        id<MTLBlitCommandEncoder> blit=[cb blitCommandEncoder];
        if(!blit)return 8;
        [blit copyFromTexture:tex sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
            sourceSize:MTLSizeMake(width,height,1) toBuffer:buf destinationOffset:X5_OFFSET
            destinationBytesPerRow:pitch destinationBytesPerImage:X5_IMAGE_BYTES];
        [blit copyFromBuffer:buf sourceOffset:bytes+X5_OFFSET sourceBytesPerRow:pitch
            sourceBytesPerImage:X5_IMAGE_BYTES sourceSize:MTLSizeMake(width,height,1)
            toTexture:tex destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0,0,0)];
        [blit copyFromTexture:tex sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
            sourceSize:MTLSizeMake(width,height,1) toBuffer:buf destinationOffset:2*bytes+X5_OFFSET
            destinationBytesPerRow:pitch destinationBytesPerImage:X5_IMAGE_BYTES];
        [blit endEncoding];
        int rc=x5Complete(cb);
        if(rc)return rc;
        if(!x5_frame(buf.contents,buf.length,draw?frame:i))return draw?16:11;
        if(draw){X5Clip clip=x5_clip(frame);shaded+=clip.w*clip.h;}
        if(!x5_roundtrip(input,input+bytes,bytes,draw?frame:i))return 27;
        returned+=width*height;
        guards+=bytes-width*height*4;
    }
    if(returned!=589824 || guards!=598016 || shaded!=(draw?240687u:0u))return 26;
    puts(draw?"{\"target\":\"X5HP4NAG\",\"metal_draw\":16,\"pixels_checked\":589824,\"raster_pixels\":240687,\"guard_bytes\":598016,\"roundtrip_pixels\":589824}":
        "{\"target\":\"X5HP4NAG\",\"metal_clear_blit\":16,\"pixels_checked\":589824,\"guard_bytes\":598016,\"roundtrip_pixels\":589824}");
    return 0;
}
static bool has(io_registry_entry_t e,const char *type){
    io_iterator_t it=IO_OBJECT_NULL;
    if(IORegistryEntryCreateIterator(e,kIOServicePlane,kIORegistryIterateRecursively,&it))return false;
    bool hit=false;
    for(io_object_t item;(item=IOIteratorNext(it));){
        hit=IOObjectConformsTo(item,type);
        IOObjectRelease(item);
        if(hit)break;
    }
    IOObjectRelease(it);
    return hit;
}
#include "X5Network.h"
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
// Use the same getifaddrs snapshot for both providers. A DEXT can expose the
// BSD name on IOUserNetworkEthernet or on a child network interface.
static unsigned bsdLink(io_registry_entry_t item,const struct ifaddrs *head){
    id name=CFBridgingRelease(IORegistryEntryCreateCFProperty(item,CFSTR("BSD Name"),NULL,0));
    if(![name isKindOfClass:NSString.class] || ![name length] || [name length]>=IFNAMSIZ)return 0;
    const char *bsd=[name UTF8String];
    if(!bsd || strlen(bsd)!=[name length])return 0;
    unsigned result=0;
    for(const struct ifaddrs *a=head;a;a=a->ifa_next){
        if(!a->ifa_name || !a->ifa_addr || strcmp(a->ifa_name,bsd) ||
           (a->ifa_flags&(IFF_RUNNING|IFF_UP))!=(IFF_RUNNING|IFF_UP))continue;
        result|=1;
        if(a->ifa_addr->sa_family==AF_INET && a->ifa_addr->sa_len>=sizeof(struct sockaddr_in))
            result=x5_address(result,(const uint8_t*)&((struct sockaddr_in*)a->ifa_addr)->sin_addr,4);
        if(a->ifa_addr->sa_family==AF_INET6 && a->ifa_addr->sa_len>=sizeof(struct sockaddr_in6))
            result=x5_address(result,(const uint8_t*)&((struct sockaddr_in6*)a->ifa_addr)->sin6_addr,16);
    }
    return result;
}
static bool netTree(io_registry_entry_t root,const struct ifaddrs *head,bool wired,X5NetReport *report){
    io_iterator_t it=IO_OBJECT_NULL;
    if(IORegistryEntryCreateIterator(root,kIOServicePlane,kIORegistryIterateRecursively,&it))return false;
    for(io_object_t item;(item=IOIteratorNext(it));){
        const bool dext=wired && IOObjectConformsTo(item,"IOUserNetworkEthernet");
        if(dext){
            id server=CFBridgingRelease(IORegistryEntryCreateCFProperty(item,CFSTR("IOUserServerName"),NULL,0));
            id user=CFBridgingRelease(IORegistryEntryCreateCFProperty(item,CFSTR("IOUserClass"),NULL,0));
            if([server isEqual:@"io.miniyv.yt6801ethernet"] || [user isEqual:@"io_miniyv_yt6801ethernet"])
                report->driver=1;
        }
        if(!wired && IOObjectConformsTo(item,"AirportItlwm"))report->driver=1;
        if(dext || IOObjectConformsTo(item,"IONetworkInterface")){
            report->interface_seen=1;
            report->state|=bsdLink(item,head);
        }
        IOObjectRelease(item);
    }
    const bool valid=IOIteratorIsValid(it);
    IOObjectRelease(it);
    return valid;
}
static unsigned wifiLink(io_registry_entry_t root){
    struct ifaddrs *head=NULL;
    if(getifaddrs(&head))return 0;
    X5NetReport state={0};
    bool valid=netTree(root,head,false,&state);
    if(head)freeifaddrs(head);
    return valid?state.state:0;
}
static const char *truth(unsigned n){return n?"true":"false";}
static void linkInfo(const char *key,X5NetReport s){
    printf("\"%s\":{\"pci\":%s,\"driver_seen\":%s,\"interface_seen\":%s,"
           "\"running\":%s,\"ipv4\":%s,\"global_ipv6\":%s}",
           key,truth(s.providers),truth(s.driver),truth(s.interface_seen),
           truth(s.state&1),truth(s.state&2),truth(s.state&4));
}
static int links(void){
    io_iterator_t it=IO_OBJECT_NULL;
    struct ifaddrs *head=NULL;
    if(getifaddrs(&head))return 3;
    if(IOServiceGetMatchingServices(kIOMainPortDefault,IOServiceMatching("IOService"),&it)){
        if(head)freeifaddrs(head);
        return 3;
    }
    X5NetReport wifi={0},copper={0};
    unsigned bt=0,old=0,modern=0,transport=0;
    int loaded=-1;
    bool ok=true;
    for(io_object_t e;(e=IOIteratorNext(it));){
        if(IOObjectConformsTo(e,"IOPCIDevice")){
            int device=x5_port(number(e,CFSTR("vendor-id")),number(e,CFSTR("device-id")));
            if(device){
                X5NetReport *row=device==1?&wifi:&copper;
                if(++row->providers!=1 || !netTree(e,head,device==2,row))ok=false;
            }
        }
        if(IOObjectConformsTo(e,"IOUSBHostDevice") && number(e,CFSTR("idVendor"))==0x13d3 &&
           number(e,CFSTR("idProduct"))==0x3585){
            ++bt;
            old=has(e,"SimpleMtkBtFw");
            modern=has(e,"AirportMtkBtFw");
            transport=has(e,"IOBluetoothHCIController") || has(e,"IOBluetoothHostControllerUSBTransport");
            int flag=0;
            if(x5_boolean(e,CFSTR("FirmwareLoaded"),&flag))loaded=flag;
        }
        IOObjectRelease(e);
    }
    if(!IOIteratorIsValid(it))ok=false;
    IOObjectRelease(it);
    if(head)freeifaddrs(head);
    if(!ok || !x5_net_unambiguous(wifi,copper,bt,old,modern))return 4;
    printf("{\"mode\":\"links\",");
    linkInfo("mt7922",wifi);
    printf(",");
    linkInfo("yt6801",copper);
    printf(",\"bt_13d3_3585\":{\"usb\":%s,\"legacy_service\":%s,\"airport_service\":%s,"
           "\"firmware_loaded\":%s,\"transport_seen\":%s},\"internet_tested\":false}\n",
           truth(bt),truth(old),truth(modern),loaded<0?"null":truth(loaded),truth(transport));
    return 0;
}
static unsigned scan(void){
    unsigned state=0;
    io_iterator_t it=IO_OBJECT_NULL;
    if(IOServiceGetMatchingServices(kIOMainPortDefault,IOServiceMatching("IOService"),&it))return UINT32_MAX;
    for(io_object_t e;(e=IOIteratorNext(it));){
        if(IOObjectConformsTo(e,"IOPCIDevice")){
            unsigned v=number(e,CFSTR("vendor-id")),d=number(e,CFSTR("device-id"));
            if(v==0x14c3 && d==0x7922){
                state|=1;
                if(has(e,"IOPCIEDeviceWrapper"))state|=2;
                if(has(e,"AirportItlwm"))state|=4;
                if(has(e,"IONetworkInterface"))state|=8|(wifiLink(e)<<13);
            }
            if(number(e,CFSTR("layout-id"))==21 && has(e,"AppleHDAController"))state|=256;
        }
        if(IOObjectConformsTo(e,"IOUSBHostDevice")){
            unsigned v=number(e,CFSTR("idVendor")),d=number(e,CFSTR("idProduct"));
            if(v==0x13d3 && d==0x3585){
                state|=16;
                if(has(e,"SimpleMtkBtFw") || has(e,"AirportMtkBtFw"))state|=32;
                if(has(e,"IOBluetoothHCIController") || has(e,"IOBluetoothHostControllerUSBTransport"))state|=64;
            }
            if(v==0x04f2 && d==0xb7dd)state|=128;
        }
        if(IOObjectConformsTo(e,"IOHDACodecDevice") && number(e,CFSTR("IOHDACodecVendorID"))==0x14f11f87)state|=512;
        if(IOObjectConformsTo(e,"IOACPIPlatformDevice")){
            io_name_t name={};
            if(!IORegistryEntryGetName(e,name) && !strcmp(name,"TPAD")){
                state|=1024;
                if(has(e,"VoodooI2CHIDDevice"))state|=2048;
                if(has(e,"AppleMultitouchTrackpadHIDEventDriver"))state|=4096;
            }
        }
        IOObjectRelease(e);
    }
    if(!IOIteratorIsValid(it))state=UINT32_MAX;
    IOObjectRelease(it);
    return state;
}
int main(int argc,const char **argv){
    if(argc==2 && !strcmp(argv[1],"--links")){@autoreleasepool{return links();}}
    if(argc==2 && !strcmp(argv[1],"--audio")){int in=endpoint(1),out=endpoint(0);return in && out?0:4;}
    if(argc==2 && !strcmp(argv[1],"--camera")){@autoreleasepool{return cameras();}}
    if(argc==2 && !strcmp(argv[1],"--graphics")){@autoreleasepool{return graphics(X5Clear);}}
    if(argc==2 && !strcmp(argv[1],"--compute")){@autoreleasepool{return graphics(X5Compute);}}
    if(argc==2 && !strcmp(argv[1],"--draw")){@autoreleasepool{return graphics(X5Draw);}}
    if(argc==2 && !strcmp(argv[1],"--precompiled")){@autoreleasepool{
        x5Precompiled=true;
        return graphics(X5Native);
    }}
    if(argc==2 && !strcmp(argv[1],"--metal-relay")){@autoreleasepool{return graphics(X5Relay);}}
    if(argc==2 && !strcmp(argv[1],"--metal-edges")){@autoreleasepool{return graphics(X5Edges);}}
    if(argc==2 && !strcmp(argv[1],"--metal-volume")){@autoreleasepool{return graphics(X5Volumes);}}
    if(argc==2 && !strcmp(argv[1],"--native")){@autoreleasepool{return graphics(X5Native);}}
    if(argc==2 && !strcmp(argv[1],"--panel-clock"))return primarySchedule();
    if(argc==2 && !strcmp(argv[1],"--timing"))return schedule();
    if(argc>2 || (argc==2 && strcmp(argv[1],"--watch")))return 2;
    const char *keys[]={"wifi_pci","wifi_wrapper","wifi_driver","wifi_interface","bt_usb","bt_fw_service",
        "bt_transport","camera_usb","hda_layout21","hda_codec","tpad_acpi","tpad_hid","tpad_multitouch","wifi_running","wifi_ipv4","wifi_global_v6"};
    unsigned prev=UINT32_MAX;
    for(unsigned pass=0;pass<(argc==2?30u:1u);pass++){
        if(pass)sleep(2);
        @autoreleasepool{
            const unsigned status=scan();
            if(status==UINT32_MAX){if(argc!=2)return 3;continue;}
            if(status!=prev){
                printf("{\"sample\":%u",pass);
                for(unsigned n=0;n<sizeof(keys)/sizeof(*keys);n++)
                    printf(",\"%s\":%s",keys[n],(status&(1u<<n))?"true":"false");
                puts("}");fflush(stdout);
            }
            prev=status;
        }
    }
    return prev==UINT32_MAX?3:0;
}
