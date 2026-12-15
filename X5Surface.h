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
#ifdef __OBJC__
#import <Foundation/Foundation.h>
static inline id<NSCopying> nvmtl_surface_plane_key(uint32_t sid, NSUInteger plane) {
    uint64_t n;
    if (x5_surface_number(sid,plane,&n)) return @(n);
    return [NSString stringWithFormat:@"%u:%lu",sid,(unsigned long)plane];
}
#endif
