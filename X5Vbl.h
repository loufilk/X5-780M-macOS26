#pragma once
#include <stdint.h>
typedef struct {uint64_t ns,ticks,timer,service,late_us;} X5Vbl;
static inline int x5_vbl_delta(X5Vbl a,X5Vbl b,X5Vbl *out){
    if(!out || b.ns<=a.ns || b.ns-a.ns<900000000 || b.ns-a.ns>3000000000 ||
       b.ticks<a.ticks || b.timer<a.timer || b.service<a.service || b.late_us<a.late_us)return 0;
    X5Vbl d={b.ns-a.ns,b.ticks-a.ticks,b.timer-a.timer,b.service-a.service,b.late_us-a.late_us};
    *out=d;
    return 1;
}
