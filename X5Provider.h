#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define X5_RADV_COOKIE UINT64_C(0x583501001900000c)
static inline int x5_sibling(const char *image,char *out,size_t capacity){
    static const char suffix[]="/NVMTLDriver.bundle/Contents/MacOS/NVMTLDriver";
    static const char file[]="/nvmtl/libvulkan_radeon.dylib";
    if(!image || !out || image[0]!='/')return 0;
    size_t n=strlen(image);
    if(n<=sizeof(suffix)-1 || strcmp(image+n-(sizeof(suffix)-1),suffix))return 0;
    size_t base=n-(sizeof(suffix)-1);
    if(base>capacity || sizeof(file)>capacity-base)return 0;
    memcpy(out,image,base);
    memcpy(out+base,file,sizeof file);
    return 1;
}

// Counts from a single plugin image. They describe process-wide work.
// Only isolated probes require one accepted submit between two samples.
typedef struct {uint64_t begun,submitted,abandoned;} X5Commands;
static inline int x5_commands_valid(X5Commands a){
    return a.abandoned<=a.begun && a.submitted<=a.begun-a.abandoned;
}
static inline int x5_commands_follow(X5Commands prev,X5Commands now){
    return x5_commands_valid(prev) && x5_commands_valid(now) &&
           now.begun>=prev.begun && now.submitted>=prev.submitted && now.abandoned>=prev.abandoned;
}
static inline int x5_one_submit(X5Commands a,X5Commands b){
    return x5_commands_follow(a,b) && a.begun-a.abandoned>a.submitted &&
           b.submitted-a.submitted==1 && b.abandoned==a.abandoned;
}

// An isolated qualification process cannot have earlier allocation refusals.
static inline int x5_no_refusals(const uint64_t *v,unsigned n){
    return v && n==4 && !(v[0]|v[1]|v[2]|v[3]);
}

#include "X5Binding.h"
#include "X5Progress.h"
// Pin once, then compare every sample without replacing the baseline.
static inline int x5_sample(uint64_t *pin,const uint64_t *identity,const uint64_t *progress){
    if(!pin || !x5_binding_valid(identity) || !x5_progress_valid(progress) ||
       identity[X5_B_EPOCH]!=progress[X5_P_EPOCH])return 0;
    if(pin[0])return x5_binding_same(pin,identity);
    for(unsigned i=0;i<X5_BIND_LEN;i++)if(pin[i])return 0;
    memcpy(pin,identity,X5_BIND_LEN*sizeof(uint64_t));
    return 1;
}
