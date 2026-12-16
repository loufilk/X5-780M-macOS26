// SPDX-License-Identifier: MIT
// Windows-only executable fixture, one serial encoder. Prebuilt pipelines
// specialize the reviewed metal2vulkan module, not the Darwin translator ABI.
#include "X5Edge.h"
static const X5EdgeShape *edgeShape;
static const VkPipeline *edgePipes;
static VkPipelineLayout edgeLayout;
static unsigned edgeMask,edgeRequests,edgeGrids,edgeCommands;
static int edgeBound,edgePending;
static uint32_t edgePC[12],edgeLocal[3];
static PFN_vkCmdBindPipeline edgeBind;
static PFN_vkCmdPushConstants edgePush;
static PFN_vkCmdDispatch edgeDispatch;
static int edgeSize(unsigned m,uint32_t actual[3]){
    for(unsigned i=0;i<3;i++){
        uint32_t n=edgeShape->grid[i],l=edgeShape->local[i];
        actual[i]=(m&(1u<<i))?n%l:(n>=l?l:0);
        if(!actual[i])return 0;
    }
    return 1;
}
static VkPipeline edgeSelect(nvk_pipeline *p,const uint32_t local[3]){
    if(!p || p->layout!=(void *)edgeLayout || !edgeShape)return VK_NULL_HANDLE;
    for(unsigned m=0;m<8;m++){
        uint32_t size[3];
        if(!edgeSize(m,size) || memcmp(size,local,sizeof size))continue;
        if(edgeRequests&(1u<<m))return VK_NULL_HANDLE;
        edgeRequests|=1u<<m;
        return edgePipes[m];
    }
    return VK_NULL_HANDLE;
}
static VKAPI_ATTR void VKAPI_CALL edge_bind(VkCommandBuffer cb,VkPipelineBindPoint bp,VkPipeline pipe){
    if(cb!=enc.cb || !pipe || bp!=VK_PIPELINE_BIND_POINT_COMPUTE || edgePending){enc.encoding_error=1;return;}
    for(unsigned m=0;m<8;m++)if(edgePipes[m]==pipe){
        if(!edgeSize(m,edgeLocal) || !(edgeRequests&(1u<<m)) || (edgeMask&(1u<<m)))break;
        edgeBound=1;edgeMask|=1u<<m;
        edgeBind(cb,bp,pipe);
        return;
    }
    enc.encoding_error=1;
}
static VKAPI_ATTR void VKAPI_CALL edge_push(VkCommandBuffer cb,VkPipelineLayout pl,VkShaderStageFlags stage,
        uint32_t offset,uint32_t bytes,const void *data){
    if(enc.encoding_error || !edgeBound || edgePending || cb!=enc.cb || pl!=edgeLayout ||
       stage!=VK_SHADER_STAGE_COMPUTE_BIT || offset || bytes!=sizeof edgePC || !data){enc.encoding_error=1;return;}
    memcpy(edgePC,data,sizeof edgePC);
    edgePending=1;
}
static VKAPI_ATTR void VKAPI_CALL edge_dispatch(VkCommandBuffer cb,uint32_t x,uint32_t y,uint32_t z){
    const uint32_t count[3]={x,y,z};
    uint32_t pc[16];
    if(enc.encoding_error || !edgePending || cb!=enc.cb ||
       memcmp(edgePC,edgeShape->grid,sizeof edgeShape->grid) ||
       !x5_air_part(edgePC,edgeShape->local,edgeLocal,count,pc)){enc.encoding_error=1;return;}
    for(unsigned i=0;i<3;i++)if(count[i]>g_lim.maxComputeWorkGroupCount[i]){enc.encoding_error=1;return;}
    edgePush(cb,edgeLayout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof pc,pc);
    edgeDispatch(cb,x,y,z);
    ++edgeCommands;edgePending=0;
}
int x5_plugin_edges(VkCommandBuffer cb,VkPipelineLayout pl,const VkPipeline pipes[8],
                    VkDescriptorSet first,VkDescriptorSet second,const VkPhysicalDeviceLimits *lim,
                    unsigned which,unsigned *commands){
    if(!commands || !cb || cb!=enc.cb || !pl || !pipes || !first || !second || !lim ||
       g_state!=1 || which!=edgeGrids || which>=X5_EDGE_N || edgeShape)return -1;
    g_lim=*lim;
    for(int d=0;d<3;++d){
        if(g_lim.maxComputeWorkGroupCount[d]<2)return -1;
        g_lim.maxComputeWorkGroupCount[d]=2;
    }
    unsigned required=0,before=edgeCommands;
    for(unsigned m=0;m<8;m++)if(pipes[m])required|=1u<<m;
    edgeShape=&x5_edge_shapes[which];edgePipes=pipes;edgeLayout=pl;
    edgePending=edgeBound=0;edgeMask=edgeRequests=0;
    edgeBind=pvkCmdBindPipeline;edgePush=pvkCmdPushConstants;edgeDispatch=pvkCmdDispatch;
    pvkCmdBindPipeline=edge_bind;pvkCmdPushConstants=edge_push;pvkCmdDispatch=edge_dispatch;
    nvk_pipeline p={0};p.layout=(void *)pl;
    snapshots[0]=first;snapshots[1]=second;
    nvmtl_vk_cmd_dispatch_threads(&enc,&p,edgeShape->grid,edgeShape->local);
    snapshots[0]=snapshots[1]=VK_NULL_HANDLE;
    pvkCmdBindPipeline=edgeBind;pvkCmdPushConstants=edgePush;pvkCmdDispatch=edgeDispatch;
    edgeShape=NULL;edgePipes=NULL;edgeLayout=VK_NULL_HANDLE;
    const unsigned expected[X5_EDGE_N]={27,12,1,8,12,18};
    if(enc.encoding_error || enc.skipped || !edgeBound || edgePending || edgeMask!=required ||
       edgeRequests!=required || edgeCommands-before!=expected[which])return -1;
    *commands=edgeCommands;
    ++edgeGrids;
    return 0;
}
int x5_plugin_edges_close(void){
    drain();
    return enc.cb || enc.pool || edgeGrids!=X5_EDGE_N || allocated!=edgeGrids ||
           retired!=edgeGrids || g_cmd_begun!=retired || drained!=1 || reuses+1!=retired?-1:0;
}
