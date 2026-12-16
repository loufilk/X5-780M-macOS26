// SPDX-License-Identifier: MIT
#pragma once
#include "X5Edge.h"
#if defined(__APPLE__)
#include <CommonCrypto/CommonDigest.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#else
#error Select a supported X5 readback platform
#endif
// Serialized only after the full guard comparison. Use a canonical prefix
// because RADV also checks extra transfer padding outside the Metal buffer.
typedef struct {
    char items[X5_EDGE_N*67];
    unsigned count;
} X5EdgeProof;
static inline int x5_shape_record(X5EdgeProof *proof,const void *data,size_t bytes,unsigned index,const X5EdgeShape *shape){
    if(!proof || index>=X5_EDGE_N || index!=proof->count || !x5_shape_match(data,bytes,shape))return 0;
    unsigned char h[32];
#if defined(__APPLE__)
    if(!CC_SHA256(data,X5_EDGE_BYTES,h))return 0;
#else
    BCRYPT_ALG_HANDLE alg=NULL;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,NULL,0)<0)return 0;
    const NTSTATUS rc=BCryptHash(alg,NULL,0,(PUCHAR)data,X5_EDGE_BYTES,h,sizeof h);
    if(BCryptCloseAlgorithmProvider(alg,0)<0 || rc<0)return 0;
#endif
    static const char hex[]="0123456789abcdef";
    size_t pos=67*index;
    if(index)proof->items[pos-1]=',';
    proof->items[pos++]='"';
    for(unsigned i=0;i<32;i++){
        proof->items[pos++]=hex[h[i]>>4];
        proof->items[pos++]=hex[h[i]&15];
    }
    proof->items[pos++]='"';
    proof->items[pos]='\0';
    ++proof->count;
    return 1;
}
static inline int x5_edge_record(X5EdgeProof *proof,const void *data,size_t bytes,unsigned index){
    return index<X5_EDGE_N && x5_shape_record(proof,data,bytes,index,&x5_edge_shapes[index]);
}
