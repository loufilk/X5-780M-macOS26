// CoreGraphics mode inventory and real callback cadence. Only changes a mode on request.
// Build on the host as a macOS x86_64 CLI. No EDID injection, privilege or private API.
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <dlfcn.h>
#include <string.h>
#include <time.h>
#include <stdatomic.h>
typedef void *R;
typedef uint32_t U;
typedef int32_t (*Handler)(R,const void*,const void*,uint64_t,uint64_t*,R);
#define API(t,n,...) static t (*n)(__VA_ARGS__)
#define GET(n) do { n=lookup(#n); } while(0)
static R lookup(const char *s){
    R r=dlsym(RTLD_DEFAULT,s);
    if(!r){fprintf(stderr,"Missing %s\n",s);exit(3);}
    return r;
}
API(U,CGMainDisplayID,void);
API(R,CGDisplayCopyDisplayMode,U);
API(R,CGDisplayCopyAllDisplayModes,U,R);
API(size_t,CGDisplayModeGetWidth,R);
API(size_t,CGDisplayModeGetHeight,R);
API(size_t,CGDisplayModeGetPixelWidth,R);
API(size_t,CGDisplayModeGetPixelHeight,R);
API(double,CGDisplayModeGetRefreshRate,R);
API(int,CGBeginDisplayConfiguration,R*);
API(int,CGConfigureDisplayWithDisplayMode,R,U,R,R);
API(int,CGCompleteDisplayConfiguration,R,int);
API(int,CGCancelDisplayConfiguration,R);
static int change(U id,R mode){
    R txn=0;
    int err=CGBeginDisplayConfiguration(&txn);
    if(err)return err;
    err=CGConfigureDisplayWithDisplayMode(txn,id,mode,0);
    if(err){CGCancelDisplayConfiguration(txn);return err;}
    return CGCompleteDisplayConfiguration(txn,1); // kCGConfigureForSession, never permanent
}
API(long,CFArrayGetCount,R);
API(R,CFArrayGetValueAtIndex,R,long);
API(R,CFDictionaryCreate,R,const R*,const R*,long,R,R);
API(void,CFRelease,R);
API(int,CVDisplayLinkCreateWithCGDisplay,U,R*);
API(int,CVDisplayLinkSetOutputCallback,R,Handler,R);
API(int,CVDisplayLinkStart,R);
API(int,CVDisplayLinkStop,R);
API(void,CVDisplayLinkRelease,R);

static _Atomic unsigned count;
static uint64_t sample[3000];
static int32_t tick(R a,const void*b,const void*c,uint64_t d,uint64_t*e,R f) {
    (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;
    unsigned n=atomic_load_explicit(&count,memory_order_relaxed);
    if(n<3000){
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC,&t);
        sample[n]=(uint64_t)t.tv_sec*1000000000+t.tv_nsec;
        atomic_store_explicit(&count,n+1,memory_order_release);
    }
    return 0;
}
static int cmp(const void*a,const void*b){
    double x=*(const double*)a,y=*(const double*)b;
    return (x>y)-(x<y);
}
static int measure(U id){
    R link=0;
    if(CVDisplayLinkCreateWithCGDisplay(id,&link)||!link||
       CVDisplayLinkSetOutputCallback(link,tick,0)||CVDisplayLinkStart(link)){
        puts("DisplayLink not available");return 4;
    }
    for(int i=0;i<70;i++)usleep(100000);
    if(CVDisplayLinkStop(link))return 4;
    unsigned n=atomic_load_explicit(&count,memory_order_acquire);
    CVDisplayLinkRelease(link);
    unsigned s=0,k=0,late=0;
    while(s<n && sample[s]-sample[0]<1000000000)s++;
    if(n<s+12){puts("No sample");return 5;}
    double dt[3000];
    for(unsigned j=s+1;j<n;j++){
        double t=(sample[j]-sample[j-1])*1e-6;
        if(t>25)late++;
        dt[k++]=t;
    }
    qsort(dt,k,sizeof(double),cmp);
    printf("CVDisplayLink %.2f/s n=%u p50=%.2f p95=%.2f max=%.2f ms over25=%u\n",
        k*1e9/(sample[n-1]-sample[s]),k,dt[k/2],dt[(k*95-1)/100],dt[k-1],late);
    return 0;
}
#define W CGDisplayModeGetWidth
#define H CGDisplayModeGetHeight
#define PW CGDisplayModeGetPixelWidth
#define PH CGDisplayModeGetPixelHeight
#define HZ CGDisplayModeGetRefreshRate
static void desc(const char *label,R m){
    printf("%-6s %zux%zu UI -> %zux%zu pixels, %.2f Hz\n",label,W(m),H(m),PW(m),PH(m),HZ(m));
}
int main(int argc,char **argv){
    const char *fw[]={"CoreFoundation","CoreGraphics","CoreVideo"};
    for(int j=0;j<3;j++){
        char file[160];
        snprintf(file,sizeof file,"/System/Library/Frameworks/%s.framework/%s",fw[j],fw[j]);
        if(!dlopen(file,RTLD_NOW|RTLD_GLOBAL))return 2;
    }
    GET(CGMainDisplayID);GET(CGDisplayCopyDisplayMode);GET(CGDisplayCopyAllDisplayModes);
    GET(CGDisplayModeGetWidth);GET(CGDisplayModeGetHeight);GET(CGDisplayModeGetPixelWidth);
    GET(CGDisplayModeGetPixelHeight);GET(CGDisplayModeGetRefreshRate);GET(CGBeginDisplayConfiguration);
    GET(CGConfigureDisplayWithDisplayMode);GET(CGCompleteDisplayConfiguration);GET(CGCancelDisplayConfiguration);
    GET(CFArrayGetCount);GET(CFArrayGetValueAtIndex);GET(CFDictionaryCreate);GET(CFRelease);
    GET(CVDisplayLinkCreateWithCGDisplay);GET(CVDisplayLinkSetOutputCallback);
    GET(CVDisplayLinkStart);GET(CVDisplayLinkStop);GET(CVDisplayLinkRelease);
    U id=CGMainDisplayID();
    R old=CGDisplayCopyDisplayMode(id);
    if(!old)return 3;
    desc("Before",old);
    R key=*(R*)lookup("kCGDisplayShowDuplicateLowResolutionModes"),value=*(R*)lookup("kCFBooleanTrue");
    R opts=CFDictionaryCreate(0,&key,&value,1,0,0);
    R modes=CGDisplayCopyAllDisplayModes(id,opts),candidate=0;
    if(!modes)return 3;
    const char *cmd=argc>1?argv[1]:"list";
    int hi=!strcmp(cmd,"hidpi"),standard=!strcmp(cmd,"native");
    int test=!strcmp(cmd,"small-test");
    if(!hi&&!standard&&!test&&strcmp(cmd,"list")&&strcmp(cmd,"rate")&&strcmp(cmd,"status"))return 8;
    int want=hi||standard||test;
    size_t targetW=hi?1280:test?1920:2560, targetH=hi?800:test?1200:1600;
    size_t pixelsW=test?1920:2560,pixelsH=test?1200:1600;
    int originalPanel=PW(old)==2560&&PH(old)==1600;
    int testRestore=standard&&PW(old)==1920&&PH(old)==1200&&HZ(old)==0;
    for(long j=0;j<CFArrayGetCount(modes);j++){
        R m=CFArrayGetValueAtIndex(modes,j);
        if(!strcmp(cmd,"list")&&W(m)>=1024)desc("Mode",m);
        if(want&&PW(m)==pixelsW&&PH(m)==pixelsH&&W(m)==targetW&&H(m)==targetH
            && ((HZ(m)>=59&&HZ(m)<121)||(HZ(m)==0&&HZ(old)==0))&&HZ(m)+0.1>=HZ(old)
            && (!candidate||HZ(m)>HZ(candidate)))candidate=m;
    }
    if(want){
        if(!candidate||(!originalPanel&&!testRestore)||(test&&HZ(old)!=0)){
            puts("Exact mode unavailable. No change.");return 9;
        }
        if(W(candidate)!=W(old)||PW(candidate)!=PW(old)||HZ(candidate)>HZ(old)+0.1){
            if(change(id,candidate)){puts("Switch refused");return 6;}
            sleep(2);
            R now=CGDisplayCopyDisplayMode(id);
            if(!now||PW(now)!=pixelsW||PH(now)!=pixelsH||W(now)!=W(candidate)||H(now)!=H(candidate)||HZ(now)+0.1<HZ(candidate)){
                int rc=change(id,old);
                printf("Verification failed. Restore rc=%d\n",rc);return 7;
            }
            desc("After",now);CFRelease(now);
        }
    }
    CFRelease(old);CFRelease(modes);CFRelease(opts);
    fflush(stdout);
    return !strcmp(cmd,"rate")||!strcmp(cmd,"list") ? measure(id):0;
}
