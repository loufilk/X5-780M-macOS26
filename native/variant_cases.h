// SPDX-License-Identifier: MIT
// Exercise the unmodified variant cache under simulated Vulkan results.
#include "X5Wave.h"
static pthread_mutex_t g_var_lock=PTHREAD_MUTEX_INITIALIZER;
static X5Wave x5Wave;
static VkPipelineCache x5PipelineCache;
static unsigned createCount,dropCount,noSpace,failMode;
static int fakeHandles[NVMTL_NVAR_MAX+16];
static void *reserve_variant(void *ptr,size_t bytes){
    if(noSpace)return NULL;
    return realloc(ptr,bytes);
}
static VKAPI_ATTR VkResult VKAPI_CALL pvkCreateComputePipelines(VkDevice dev,VkPipelineCache cache,
        uint32_t n,const VkComputePipelineCreateInfo *info,const VkAllocationCallbacks *a,VkPipeline *out){
    assert(dev==g_dev && cache==x5PipelineCache && n==1 && info && !a && out);
    assert(info->stage.pSpecializationInfo->dataSize==16 && info->stage.module && info->layout);
    assert(createCount<sizeof fakeHandles/sizeof *fakeHandles);
    *out=(VkPipeline)&fakeHandles[createCount++];
    if(failMode==1)return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    if(failMode==2 && info->stage.pNext)return VK_ERROR_FEATURE_NOT_PRESENT;
    if(failMode==3){*out=VK_NULL_HANDLE;return VK_SUCCESS;}
    return VK_SUCCESS;
}
static VKAPI_ATTR void VKAPI_CALL pvkDestroyPipeline(VkDevice dev,VkPipeline p,const VkAllocationCallbacks *a){
    assert(dev==g_dev && p && !a);
    ++dropCount;
}
#define nvmtl_compute_variant select_variant
#define realloc reserve_variant
#include "Variant.inc"
#undef realloc
#undef nvmtl_compute_variant
static void variant_cases(void){
    int before=g_state;
    g_state=1;
    nvk_pipeline p={0};p.mod=&p;p.layout=&p;
    uint32_t key[3]={32,1,1};
    noSpace=1;
    assert(!select_variant(&p,key) && !createCount && !p.nvar && !p.var);
    noSpace=0;
    x5Wave=(X5Wave){32,32,1024,1};
    failMode=1;
    assert(!select_variant(&p,key) && createCount==1 && dropCount==1 && !p.nvar);
    failMode=3;
    assert(!select_variant(&p,key) && !p.nvar);
    failMode=2;
    assert(select_variant(&p,key) && createCount==4 && dropCount==2 && p.nvar==1);
    failMode=0;
    assert(select_variant(&p,key)==p.var[0].pipe && createCount==4);
    for(unsigned y=1;y<1024 && p.nvar<NVMTL_NVAR_MAX;y++)
    for(unsigned x=1;x<=1024/y && p.nvar<NVMTL_NVAR_MAX;x++){
        uint32_t l[]={x,y,1};
        if(x==32 && y==1)continue;
        if(p.nvar==NVMTL_NVAR){
            noSpace=1;unsigned count=createCount;
            assert(!select_variant(&p,l) && count==createCount && p.nvar==NVMTL_NVAR);
            assert(select_variant(&p,key)==p.var[0].pipe);
            noSpace=0;
        }
        assert(select_variant(&p,l));
    }
    assert(p.nvar==NVMTL_NVAR_MAX && p.capvar==p.nvar);
    uint32_t fresh[]={1,1,2};
    assert(!select_variant(&p,fresh) && createCount==NVMTL_NVAR_MAX+3);
    for(unsigned i=0;i<p.nvar;i++)assert(select_variant(&p,p.var[i].l)==p.var[i].pipe);
    assert(createCount==NVMTL_NVAR_MAX+3);
    free(p.var);
    g_state=before;
    puts("4096 owned variants and cache hits, two allocation failures, full cache and wave fallback");
}
