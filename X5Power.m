// Single read-only report. No serial, machine name, EC writes or fan changes.
#import <Foundation/Foundation.h>
#import <IOKit/ps/IOPowerSources.h>
#import <IOKit/ps/IOPSKeys.h>
#import "X5Power.h"
#include <limits.h>
#include <stdio.h>
#include <unistd.h>
#include <time.h>

static X5ClockPair sampleClocks(void){
    const uint64_t first=clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
    const uint64_t active=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    const uint64_t last=clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
    return (X5ClockPair){last,active,last-first};
}
static int number(id obj){
    if(![obj isKindOfClass:NSNumber.class])return -1;
    long long n=[obj longLongValue];
    return n<0 || n>INT_MAX?-1:(int)n;
}
#include <unistd.h>
#include <string.h>
static int sample(X5Trend *trend,unsigned sampleNo){
    @autoreleasepool{
        CFTypeRef snapshot=IOPSCopyPowerSourcesInfo();
        if(!snapshot)return 2;
        CFArrayRef list=IOPSCopyPowerSourcesList(snapshot);
        int rc=3;
        NSProcessInfo *os=NSProcessInfo.processInfo;
        for(CFIndex i=0;list && i<CFArrayGetCount(list);i++){
            NSDictionary *d=(__bridge NSDictionary *)IOPSGetPowerSourceDescription(snapshot,CFArrayGetValueAtIndex(list,i));
            if(![d[@kIOPSTypeKey] isEqual:@kIOPSInternalBatteryType] || number(d[@kIOPSIsPresentKey])!=1)continue;
            id src=d[@kIOPSPowerSourceStateKey];
            int ac=[src isEqual:@kIOPSACPowerValue]?1:[src isEqual:@kIOPSBatteryPowerValue]?0:-1;
            X5Power p=x5_power(number(d[@kIOPSCurrentCapacityKey]),number(d[@kIOPSMaxCapacityKey]),ac,
                number(d[@kIOPSIsChargingKey]),number(d[@kIOPSTimeToEmptyKey]),number(d[@kIOPSTimeToFullChargeKey]),
                (int)os.thermalState,(int)os.lowPowerModeEnabled);
            const unsigned events=x5_trend(trend,p);
            printf("{\"sample\":%u,\"changes\":%u,\"percent\":%d,\"minutes\":%d,\"charging\":%d,\"external\":%d,"
                   "\"atOrBelowTenPercent\":%d,\"thermalState\":%d,\"lowPowerMode\":%d}\n",
                   sampleNo,events,p.percent,p.minutes,p.charging,p.external,p.low,p.thermal,p.lowPower);
            rc=p.percent<0?4:0;
            break;
        }
        if(list)CFRelease(list);
        CFRelease(snapshot);
        return rc;
    }
}

int main(int argc,const char **argv){
    if(argc>2 || (argc==2 && strcmp(argv[1],"--watch")))return 1;
    X5Trend t={};
    int failed=0;
    X5ClockPair previous={0};
    for(unsigned i=0;i<(argc==2?30u:1u);i++){
        if(i)sleep(2);
        X5ClockPair current=sampleClocks();
        if(i)printf("{\"clock_sample\":%u,\"estimated_suspend_ms\":%lld}\n",i,
                    (long long)x5_suspended_ms(previous,current));
        previous=current;
        int rc=sample(&t,i);
        if(rc){failed=rc;if(argc==2)fprintf(stderr,"power sample %u unavailable (%d)\\n",i,rc);}
        fflush(stdout);
    }
    return failed;
}
