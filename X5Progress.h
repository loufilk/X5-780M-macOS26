#pragma once
#include <stdint.h>
// Private read-only selector. Exactly one request word and eight response words.
// The sequence namespace is global. The two counts belong to this connection.
#define X5_SEL_PROGRESS 118u
#define X5_PROGRESS_V1 UINT64_C(0x583550520001)
#define X5_PROGRESS_LEN 8u
enum X5ProgressIndex {
    X5_P_MAGIC,X5_P_EPOCH,X5_P_SUBMIT,X5_P_RETIRED,X5_P_GFX,X5_P_COMPUTE,X5_P_QUEUES,X5_P_LIVE
};
static inline int x5_progress_valid(const uint64_t *a) {
    if(!a || a[X5_P_MAGIC]!=X5_PROGRESS_V1 || !a[X5_P_EPOCH] || a[X5_P_QUEUES]!=3 ||
        a[X5_P_LIVE]!=1 || a[X5_P_RETIRED]>a[X5_P_SUBMIT] || a[X5_P_COMPUTE]>a[X5_P_SUBMIT] ||
        a[X5_P_GFX]>a[X5_P_SUBMIT]-a[X5_P_COMPUTE])return 0;
    return !!a[X5_P_SUBMIT]==!!(a[X5_P_GFX]|a[X5_P_COMPUTE]);
}
// Sequence numbers are global. Only these engine counters are per client.
// A later sample may be identical, or observe more retirements than submissions.
static inline int x5_progress_follows(const uint64_t *before,const uint64_t *after) {
    if(!x5_progress_valid(before) || !x5_progress_valid(after) ||
       before[X5_P_EPOCH]!=after[X5_P_EPOCH] || after[X5_P_SUBMIT]<before[X5_P_SUBMIT] ||
       after[X5_P_RETIRED]<before[X5_P_RETIRED] ||
       after[X5_P_GFX]<before[X5_P_GFX] || after[X5_P_COMPUTE]<before[X5_P_COMPUTE])return 0;
    const uint64_t dg=after[X5_P_GFX]-before[X5_P_GFX];
    const uint64_t dc=after[X5_P_COMPUTE]-before[X5_P_COMPUTE];
    const uint64_t ds=after[X5_P_SUBMIT]-before[X5_P_SUBMIT];
    return dg<=ds && dc<=ds-dg && (!ds || dg || dc);
}
static inline int x5_progress_proves(const uint64_t *before,const uint64_t *after,unsigned mask) {
    return mask && !(mask&~3u) && x5_progress_follows(before,after) &&
           after[X5_P_RETIRED]==after[X5_P_SUBMIT] &&
           (!(mask&1) || after[X5_P_COMPUTE]>before[X5_P_COMPUTE]) &&
           (!(mask&2) || after[X5_P_GFX]>before[X5_P_GFX]);
}
