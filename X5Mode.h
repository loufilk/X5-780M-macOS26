#pragma once
#include <stdint.h>
// Match both UI and backing pixels, not the width label alone.
typedef struct { uint64_t w,h,pw,ph; double hz; } X5Mode;
static inline int x5_rate(double hz){
    return (hz>=59.0 && hz<=61.0)?60:((hz>=118.0 && hz<=121.0)?120:0);
}
static inline int x5_mode(X5Mode current,X5Mode next,int retina){
    int old=x5_rate(current.hz), rate=x5_rate(next.hz);
    return old && rate>=old && current.pw==2560 && current.ph==1600 &&
        next.pw==2560 && next.ph==1600 && next.w==(retina?1280u:2560u) && next.h==(retina?800u:1600u);
}
static inline int x5_same_mode(X5Mode a,X5Mode b){
    return a.w==b.w && a.h==b.h && a.pw==b.pw && a.ph==b.ph && x5_rate(a.hz) &&
           x5_rate(a.hz)==x5_rate(b.hz);
}
