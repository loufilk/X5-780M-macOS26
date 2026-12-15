#pragma once
#include <stdint.h>
namespace x5 {
// A 1 s sample has one frame of quantization error. Require both halves
// and the aggregate to agree before skipping the longer 2 s measurement.
inline uint32_t countRate(uint32_t first,uint32_t last,uint64_t ns) {
    if (ns<400000000ull || ns>1300000000ull) return 0;
    uint64_t frames=uint64_t((last-first)&0xffffffu)*1000000000ull;
    for (unsigned hz=60;hz<=120;hz*=2) {
        uint64_t expected=hz*ns;
        if ((frames>expected ? frames-expected : expected-frames)<=1050000000ull)
            return hz*1000;
    }
    return 0;
}
inline uint32_t consistentRate(uint32_t a,uint32_t b,uint32_t c,uint64_t t1,uint64_t t2) {
    auto r=countRate(a,b,t1);
    return r && r==countRate(b,c,t2) && r==countRate(a,c,t1+t2) ? r : 0;
}
inline bool timing(uint32_t w,uint32_t h,uint32_t ht,uint32_t vt,uint32_t mhz) {
    return w==2560 && h==1600 && ht==2720 && vt==1700 && (mhz==60000 || mhz==120000);
}
// Maintain phase through missed callbacks. Skip old slots; never synthesize fence signals.
inline uint64_t phase(uint64_t due,uint64_t at,uint64_t period) {
    if (!period || !due) return at;
    if (at<due) return due;
    return at-(at-due)%period;
}
// Separate timer scheduling losses from time spent running callbacks.
inline uint64_t missed(uint64_t due,uint64_t now,uint64_t period) {
    return due && now>due && period?(now-due)/period:0;
}
struct Alarm { uint64_t next, fire; };
inline Alarm alarmAt(uint64_t last,uint64_t now,uint64_t period,uint64_t lead) {
    uint64_t base=phase(last,now,period);
    if (!period || base>UINT64_MAX-period) return {0,0};
    uint64_t next=base+period;
    return {next,lead<period && lead<next-now ? next-lead : next};
}
}
