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
