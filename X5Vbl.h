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

typedef struct {uint64_t entry,width,height,ht,vt,mhz,reported;} X5PanelClock;
// 0: invalid window, -1: callback mismatch, 1: within one tick of nominal.
// A match does not establish physical scanout, a frame flip, or desktop FPS.
static inline int x5_panel_interval(X5PanelClock a,X5PanelClock b,X5Vbl d,uint64_t *rate){
    if(!rate || !a.entry || a.entry!=b.entry || a.width!=2560 || a.height!=1600 ||
       a.ht!=2720 || a.vt!=1700 || b.width!=a.width || b.height!=a.height ||
       b.ht!=a.ht || b.vt!=a.vt || b.mhz!=a.mhz || (a.mhz!=60000 && a.mhz!=120000) ||
       a.reported!=b.reported || (a.reported && a.reported!=a.mhz) ||
       d.ns<900000000 || d.ns>3000000000ull || d.ticks>1081)return 0;
    uint64_t observed=d.ticks*1000000000000ull,expected=d.ns*a.mhz;
    *rate=(observed+d.ns/2)/d.ns;
    uint64_t error=observed>expected?observed-expected:expected-observed;
    return error<=1000000000000ull?1:-1;
}
