// SPDX-License-Identifier: MIT
// Windows Vulkan reference only. No macOS framework or Darwin driver loaded.
#define X5_TRIAL_LIBRARY
#define X5_AIR
#include "../gpu26.cpp"
#include "X5Edge.h"
static_assert(X5_EDGE_BYTES<=X5_BYTES);
#ifdef X5_PLUGIN_QUEUE
extern "C" int x5_plugin_edges(VkCommandBuffer,VkPipelineLayout,const VkPipeline[8],VkDescriptorSet,
                               VkDescriptorSet,const VkPhysicalDeviceLimits *,unsigned,unsigned *);
extern "C" int x5_plugin_edges_close(void);
#endif
struct EdgeTrial:Trial {
    VkPipeline variants[8]{};
    uint32_t made=0,commands=0;
    ~EdgeTrial(){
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
    void specialize(uint32_t mask,const uint32_t size[3]){
        const VkSpecializationMapEntry entries[]={
            {0,0,4},{1,4,4},{2,8,4},{3,12,4},{4,16,4},{5,0,4},{6,4,4},{7,8,4}};
        const uint32_t values[]={size[0],size[1],size[2],VK_TRUE,VK_FALSE};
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
    void grid(unsigned index){
        const X5EdgeShape &s=x5_edge_shapes[index];
        uint32_t counts[8][3]={};
        for(unsigned m=0;m<8;m++){
            uint32_t sizes[3];
            for(unsigned i=0;i<3;i++){
                const bool tail=m&(1u<<i);
                sizes[i]=tail?s.grid[i]%s.local[i]:s.local[i];
                counts[m][i]=tail?(sizes[i]?1:0):s.grid[i]/s.local[i];
            }
            if(counts[m][0] && counts[m][1] && counts[m][2])specialize(m,sizes);
        }
        begin();
#ifdef X5_PLUGIN_QUEUE
        require(!x5_plugin_edges(cb,dispatchLayout,variants,set,second,&props.limits,index,&commands),"plugin edge");
#else
        vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
        for(unsigned m=0;m<8;m++)if(variants[m]){
            uint32_t pc[16]={};
            for(unsigned i=0;i<3;i++){
                pc[i]=(m&(1u<<i))?s.grid[i]/s.local[i]:0;
                pc[3]|=(s.local[i]-1)<<(10*i);
                pc[4+i]=s.grid[i];
            }
            vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,variants[m]);
            vkCmdPushConstants(cb,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof pc,pc);
            vkCmdDispatch(cb,counts[m][0],counts[m][1],counts[m][2]);++commands;
        }
#endif
        finish(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT);
        require(x5_edge_match(ptr,total,index),"3D guard or position mismatch");
        clearVariants();
    }
};
int main(){
    try{
        EdgeTrial t;t.start();
        for(unsigned i=0;i<X5_EDGE_N;i++)t.grid(i);
#ifdef X5_PLUGIN_QUEUE
        require(t.commands==78 && t.made==24 && !x5_plugin_edges_close(),"plugin edge coverage");
#else
        require(t.commands==24 && t.made==24,"edge coverage");
#endif
        std::printf("{\"grids\":%u,\"variants\":%u,\"dispatches\":%u,\"positions\":9641,"
                    "\"bytes\":%u,\"dedicated\":%s}\n",X5_EDGE_N,t.made,t.commands,
                    X5_EDGE_N*t.total,t.dedicated()?"true":"false");
        return 0;
    }catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
