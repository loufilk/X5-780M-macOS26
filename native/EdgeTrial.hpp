// SPDX-License-Identifier: MIT
#pragma once
#include "X5Edge.h"
#ifdef X5_EDGE_PROOF
#include "X5EdgeProof.h"
#endif
static_assert(X5_EDGE_BYTES<=X5_BYTES);
#ifdef X5_PLUGIN_QUEUE
extern "C" int x5_plugin_edges(VkCommandBuffer,VkPipelineLayout,const VkPipeline[8],VkDescriptorSet,
                               VkDescriptorSet,const VkPhysicalDeviceLimits *,unsigned,unsigned *);
extern "C" int x5_plugin_edges_close(void);
#endif
struct EdgeTrial:Trial {
    VkPipeline variants[8]{};
#ifdef X5_EDGE_PROOF
    X5EdgeProof proof{};
#endif
    uint32_t made=0,commands=0;
    ~EdgeTrial(){
#ifdef X5_DIRECT
        if(!attached)return;
#endif
        if(d){vkDeviceWaitIdle(d);clearVariants();}
    }
    void clearVariants(){
        for(auto &v:variants)if(v){vkDestroyPipeline(d,v,nullptr);v=nullptr;}
    }
    void start(){
        init();
        prepare();
        vkDestroyShaderModule(d,shader,nullptr);
        shader=nullptr;
        load("edge.spv",shader);
        switchEngine();
    }
    void specialize(uint32_t mask,const uint32_t size[3],VkBool32 regions=VK_TRUE){
        const VkSpecializationMapEntry entries[]={
            {0,0,4},{1,4,4},{2,8,4},{3,12,4},{4,16,4},{5,0,4},{6,4,4},{7,8,4}};
        const uint32_t values[]={size[0],size[1],size[2],regions,VK_FALSE};
        VkSpecializationInfo spec{8,entries,sizeof values,values};
        VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
#ifdef X5_PLUGIN_QUEUE
        ci.layout=dispatchLayout;
#else
        ci.layout=layout;
#endif
        ci.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,nullptr,0,
                  VK_SHADER_STAGE_COMPUTE_BIT,shader,"main",&spec};
        OK(vkCreateComputePipelines(d,cache,1,&ci,nullptr,&variants[mask]));
        require(variants[mask],"missing edge pipeline");
        ++made;
    }
    void makeGrid(unsigned index,uint32_t (&counts)[8][3]){
        require(index<X5_EDGE_N,"grid index");
        const X5EdgeShape &s=x5_edge_shapes[index];
        for(unsigned m=0;m<8;m++){
            uint32_t sizes[3];
            for(unsigned i=0;i<3;i++){
                const bool tail=m&(1u<<i);
                sizes[i]=tail?s.grid[i]%s.local[i]:s.local[i];
                counts[m][i]=tail?(sizes[i]?1:0):s.grid[i]/s.local[i];
            }
            if(counts[m][0] && counts[m][1] && counts[m][2])specialize(m,sizes);
        }
    }
    template<class Dispatch> void recordGrid(unsigned index,VkCommandBuffer cmd,Dispatch dispatch){
        const X5EdgeShape &s=x5_edge_shapes[index];
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
        for(unsigned m=0;m<8;m++)if(variants[m]){
            uint32_t pc[16]={};
            for(unsigned i=0;i<3;i++){
                pc[i]=(m&(1u<<i))?s.grid[i]/s.local[i]:0;
                pc[3]|=(s.local[i]-1)<<(10*i);
                pc[4+i]=s.grid[i];
            }
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,variants[m]);
            vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof pc,pc);
            dispatch(m);++commands;
        }
    }
    void grid(unsigned index){
        uint32_t counts[8][3]={};
        makeGrid(index,counts);
        begin();
#ifdef X5_PLUGIN_QUEUE
        require(!x5_plugin_edges(cb,dispatchLayout,variants,set,second,&props.limits,index,&commands),"plugin edge");
#else
        recordGrid(index,cb,[&](unsigned m){vkCmdDispatch(cb,counts[m][0],counts[m][1],counts[m][2]);});
#endif
        finish(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT);
#ifdef X5_MOCK
        unchanged();++recorded;
#elif defined(X5_EDGE_PROOF)
        require(x5_edge_record(&proof,ptr,total,index),"3D readback or digest failure");
#else
        require(x5_edge_match(ptr,total,index),"3D guard or position mismatch");
#endif
        clearVariants();
    }
};
