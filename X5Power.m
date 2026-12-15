// Single read-only report. No serial, machine name, EC writes or fan changes.
#import <Foundation/Foundation.h>
#import <IOKit/ps/IOPowerSources.h>
#import <IOKit/ps/IOPSKeys.h>
#import "X5Power.h"
#include <limits.h>
#include <stdio.h>
static int number(id obj){
    if(![obj isKindOfClass:NSNumber.class])return -1;
    long long n=[obj longLongValue];
    return n<0 || n>INT_MAX?-1:(int)n;
}
int main(void){
    @autoreleasepool{
        CFTypeRef snapshot=IOPSCopyPowerSourcesInfo();
        if(!snapshot)return 2;
        CFArrayRef list=IOPSCopyPowerSourcesList(snapshot);
        int rc=3;
        NSProcessInfo *os=NSProcessInfo.processInfo;
        for(CFIndex i=0;list && i<CFArrayGetCount(list);i++){
            NSDictionary *d=(__bridge NSDictionary *)IOPSGetPowerSourceDescription(snapshot,CFArrayGetValueAtIndex(list,i));
            if(![d[@kIOPSTypeKey] isEqual:@kIOPSInternalBatteryType] || number(d[@kIOPSIsPresentKey])==0)continue;
            id src=d[@kIOPSPowerSourceStateKey];
            int ac=[src isEqual:@kIOPSACPowerValue]?1:[src isEqual:@kIOPSBatteryPowerValue]?0:-1;
            X5Power p=x5_power(number(d[@kIOPSCurrentCapacityKey]),number(d[@kIOPSMaxCapacityKey]),ac,
                number(d[@kIOPSIsChargingKey]),number(d[@kIOPSTimeToEmptyKey]),number(d[@kIOPSTimeToFullChargeKey]),
                (int)os.thermalState,(int)os.lowPowerModeEnabled);
            printf("{\"percent\":%d,\"minutes\":%d,\"charging\":%d,\"external\":%d,"
                   "\"atOrBelowTenPercent\":%d,\"thermalState\":%d,\"lowPowerMode\":%d}\n",
                   p.percent,p.minutes,p.charging,p.external,p.low,p.thermal,p.lowPower);
            rc=p.percent<0?4:0;
            break;
        }
        if(list)CFRelease(list);
        CFRelease(snapshot);
        return rc;
    }
}
