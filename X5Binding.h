// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
// Read-only connection identity. IDs identify IORegistry entries for this boot only.
#define X5_SEL_BINDING 122u
#define X5_BIND_V1 UINT64_C(0x583542490001)
enum X5BindingIndex {
    X5_B_MAGIC,X5_B_SERVICE,X5_B_PARENT,X5_B_EPOCH,X5_B_PCI,X5_B_SUBSYSTEM,
    X5_B_REVISION,X5_B_CU,X5_B_RB,X5_B_FLAGS,X5_B_QUEUES,X5_BIND_LEN
};
static inline int x5_binding_valid(const uint64_t *v){
    return v && v[X5_B_MAGIC]==X5_BIND_V1 && v[X5_B_SERVICE] && v[X5_B_PARENT] &&
        v[X5_B_SERVICE]!=UINT64_MAX && v[X5_B_PARENT]!=UINT64_MAX &&
        v[X5_B_SERVICE]!=v[X5_B_PARENT] && v[X5_B_EPOCH] && v[X5_B_PCI]==0x19001002u &&
        v[X5_B_SUBSYSTEM]==0x50081d05u && v[X5_B_REVISION]==0xba && v[X5_B_CU]==12 &&
        v[X5_B_RB] && v[X5_B_RB]<=15 && v[X5_B_FLAGS]==3 && v[X5_B_QUEUES]==3;
}
static inline int x5_binding_same(const uint64_t *a,const uint64_t *b){
    if(!x5_binding_valid(a) || !x5_binding_valid(b))return 0;
    for(unsigned i=0;i<X5_BIND_LEN;i++)if(a[i]!=b[i])return 0;
    return 1;
}
