// SPDX-License-Identifier: MIT
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef void (*X5GroupSetter)(const uint32_t *,uint32_t);
typedef struct {
    uint32_t lengths[32],count,total;
    X5GroupSetter active;
} X5Group;

static inline int x5_group_assign(X5Group *g,uint64_t i,uint64_t bytes,uint32_t limit){
    if(!g || g->active || i>=32 || (bytes&15) || bytes>limit)return 0;
    const uint32_t rest=g->total-g->lengths[i];
    if(rest>limit-bytes)return 0;
    g->total=rest+(uint32_t)bytes;
    g->lengths[i]=(uint32_t)bytes;
    if(bytes && g->count<=i)g->count=(uint32_t)i+1;
    while(g->count && !g->lengths[g->count-1])--g->count;
    return 1;
}
// Keys are produced with @(index).stringValue. Reject ambiguous NSString
// integerValue conversions (e.g. "foo" masquerading as buffer zero).
static inline int x5_group_add(X5Group *g,const char *key,uint64_t bytes,uint32_t limit){
    if(!g || !bytes || !key || key[0]<'0' || key[0]>'9')return 0;
    unsigned i=(unsigned)(key[0]-'0');
    if(key[1]){
        if(!i || key[1]<'0' || key[1]>'9' || key[2])return 0;
        i=i*10+(unsigned)(key[1]-'0');
    }
    return i<32 && !g->lengths[i] && x5_group_assign(g,i,bytes,limit);
}
static inline int x5_group_begin(X5Group *g,X5GroupSetter setter){
    if(!g || g->active || (g->count && !setter))return 0;
    if(g->count){
        g->active=setter;
        setter(g->lengths,g->count);
    }
    return 1;
}
static inline void x5_group_end(X5Group *g){
    if(g->active){
        g->active(NULL,0);
        g->active=NULL;
    }
}
