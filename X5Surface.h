// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Based on luuumi-dev/nullarc #38 and #39.
#pragma once
#include <stdint.h>
static inline int x5_surface_number(uint32_t sid, uint64_t plane, uint64_t *value) {
    if (!value || plane>255) return 0;
    *value=((uint64_t)sid<<8)|plane;
    return 1;
}
// Optional publication diagnostic only. Never stall a frame for 250 ms.
static inline unsigned x5_publication_ms(const char *value) {
    if (!value || !*value) return 8;
    unsigned n=0;
    for (unsigned i=0;value[i];++i) {
        if (i>=2 || value[i]<'0' || value[i]>'9') return 8;
        n=n*10u+(unsigned)(value[i]-'0');
    }
    return n && n<=16 ? n : 8;
}
// Completion is idempotent under the per-process holder lock. An
// ambiguous pending request must not be retried as a new acquisition.
typedef uint32_t (*X5SurfaceNotify)(uint32_t,int);
static inline int x5_surface_notify(X5SurfaceNotify notify,uint32_t sid,int pending) {
    if(!notify || !sid || (pending!=0 && pending!=1))return 0;
    if(!notify(sid,pending))return 1;
    return !pending && !notify(sid,0);
}
static inline int x5_surface_acknowledged(uint64_t total,uint64_t accepted) {
    return total && accepted==total;
}
static inline int x5_surface_must_wait(int compositor,int internal,int writes,int marked) {
    return compositor && !marked && (writes || internal);
}
#ifdef __OBJC__
#import <Foundation/Foundation.h>
static inline id<NSCopying> nvmtl_surface_plane_key(uint32_t sid, NSUInteger plane) {
    uint64_t n;
    if (x5_surface_number(sid,plane,&n)) return @(n);
    return [NSString stringWithFormat:@"%u:%lu",sid,(unsigned long)plane];
}
#endif
