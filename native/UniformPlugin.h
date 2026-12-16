// SPDX-License-Identifier: MIT
// Single-owner test adapter. The plugin translator and metal2vulkan use
// different push constants. Never synthesize a grid for an indirect consumer.
#include "X5Relay.h"
static unsigned uniformCount,uniformPhase;
static uint32_t uniformLocal[3];
static PFN_vkCmdPushConstants uniformPush;
static VKAPI_ATTR void VKAPI_CALL uniformArgs(VkCommandBuffer cb,VkPipelineLayout layout,VkShaderStageFlags stage,
                                              uint32_t offset,uint32_t bytes,const void *data){
    uint32_t dst[16]={0},src[12];
    if(enc.encoding_error || enc.cb!=cb || stage!=VK_SHADER_STAGE_COMPUTE_BIT || offset || !data ||
       bytes!=sizeof src || uniformPhase>1){enc.encoding_error=1;return;}
    memcpy(src,data,sizeof src);
    if(!uniformPhase){
        const uint32_t expected[3]={8,1,1};
        if(memcmp(variant,expected,sizeof expected) || !x5_air_region(src,expected,dst) ||
           memcmp(dst+4,expected,sizeof expected)){enc.encoding_error=1;return;}
    }else{
        const uint32_t flag=0x80000000u;
        for(unsigned a=0;a<3;a++)
            if(variant[a]!=uniformLocal[a] || src[a]!=(flag|variant[a]) || src[a+3] ||
               src[a+6] || src[a+9]!=flag){enc.encoding_error=1;return;}
        // Single-region SPIR-V gets the actual grid from NumWorkgroups.
    }
    uniformPush(cb,layout,stage,0,sizeof dst,dst);
    ++uniformPhase;
}
int x5_plugin_uniform(VkCommandBuffer cb,VkPipeline producer,VkPipeline consumer,VkPipelineLayout layout,
                      VkDescriptorSet first,VkDescriptorSet second,const VkPhysicalDeviceLimits *limits,
                      VkBuffer storage,size_t bytes,unsigned index){
    X5EdgeShape shape;
    size_t offset;
    if(!cb || enc.cb!=cb || !producer || !consumer || !layout || !first || !second || !limits ||
       !storage || bytes<X5_UNIFORM_BYTES || index!=uniformCount || !x5_uniform(index,&shape,&offset) ||
       g_state!=1 || enc.encoding_error)return -1;
    nvk_pipeline p={0};p.pipe=(void *)producer;p.layout=(void *)layout;
    nvk_buffer b={0};b.buf=(void *)storage;b.size=bytes;
    g_lim=*limits;snapshots[0]=first;snapshots[1]=second;
    uniformPhase=0;memcpy(uniformLocal,shape.local,sizeof uniformLocal);
    uniformPush=pvkCmdPushConstants;pvkCmdPushConstants=uniformArgs;
    const uint32_t grid[3]={8,1,1};
    nvmtl_vk_cmd_dispatch_threads(&enc,&p,grid,grid);
    if(!enc.encoding_error && !enc.skipped && uniformPhase==1){
        nvmtl_vk_cmd_barrier(&enc);
        p.pipe=(void *)consumer;
        nvmtl_vk_cmd_dispatch_indirect_tg(&enc,&p,&b,offset,shape.local);
    }
    pvkCmdPushConstants=uniformPush;snapshots[0]=snapshots[1]=VK_NULL_HANDLE;
    if(enc.encoding_error || enc.skipped || enc.nobind || uniformPhase!=2)return -1;
    uniformCount++;
    return 0;
}
int x5_plugin_uniform_close(void){
    drain();
    if(enc.cb || enc.pool || uniformCount!=6 || allocated!=6 || retired!=6 ||
       g_cmd_begun!=6 || reuses!=5 || drained!=1)return -1;
    fprintf(stderr,"X5 NVMTL indirect 6 pool reuses 5\n");
    return 0;
}
