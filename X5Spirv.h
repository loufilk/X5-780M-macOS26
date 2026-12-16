#pragma once
#include <stdint.h>
#include <string.h>
static inline uint32_t x5_word(const unsigned char *p,size_t i){
    uint32_t v;memcpy(&v,p+i*4,4);return v;
}
// Structural check of the cached instruction stream, independent of pointer alignment.
static inline int x5_spirv_cacheable(const void *data,size_t bytes){
    const unsigned char *p=(const unsigned char *)data;
    if(!p || bytes<24 || bytes%4 || x5_word(p,0)!=0x07230203u || !x5_word(p,3) ||
       x5_word(p,3)>0x3fffffu || x5_word(p,4)!=0)return 0;
    size_t n=bytes/4;
    for(size_t i=5;i<n;){
        uint32_t length=x5_word(p,i)>>16;
        if(!length || length>n-i)return 0;
        i+=length;
    }
    return 1;
}

// A translation cache entry must define the main function used by NVMTL.
// This narrow check is in addition to the length walk. Full validation of
// offline test artifacts is performed by SPIRV-Tools.
static inline int x5_spirv_main(const void *data,size_t bytes,uint32_t model){
    if(!x5_spirv_cacheable(data,bytes))return 0;
    const unsigned char *p=(const unsigned char *)data;
    const uint32_t version=x5_word(p,1),bound=x5_word(p,3);
    if(version<0x10000 || version>0x10600 || (version&255))return 0;
    uint32_t entry=0,fn=0;
    int memory=0,label=0,complete=0;
    for(size_t at=5;at<bytes/4;){
        const uint32_t word=x5_word(p,at),count=word>>16,op=word&0xffffu;
        if(op==14){ // OpMemoryModel
            if(count!=3 || memory || fn || entry)return 0;
            memory=1;
        }else if(op==15){ // OpEntryPoint
            if(count<4 || !memory || fn || complete)return 0;
            const uint32_t id=x5_word(p,at+2);
            if(!id || id>=bound || !memchr(p+4*(at+3),0,4*(count-3)))return 0;
            if(count>=5 && x5_word(p,at+1)==model && x5_word(p,at+3)==0x6e69616du &&
               !x5_word(p,at+4)){
                if(entry)return 0;
                entry=id;
            }
        }else if(op==54){ // OpFunction
            if(count!=5 || fn || !entry)return 0;
            fn=x5_word(p,at+2);
            if(!fn || fn>=bound || (fn==entry && complete))return 0;
            label=0;
        }else if(op==248){ // OpLabel
            if(count!=2 || !fn || !x5_word(p,at+1) || x5_word(p,at+1)>=bound)return 0;
            label=1;
        }else if(op==56){ // OpFunctionEnd
            if(count!=1 || !fn)return 0;
            if(fn==entry){
                if(!label)return 0;
                complete=1;
            }
            fn=0;
        }
        at+=count;
    }
    return complete && !fn;
}
