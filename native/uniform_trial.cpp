// SPDX-License-Identifier: MIT
// Single command buffer. The dispatch operation reads its own GPU-written size.
// The Metal-to-Vulkan translator's single-region mode uses NumWorkgroups.
#define X5_TRIAL_LIBRARY
#define X5_EDGES
#define X5_EDGE_PROOF
#define X5_AIR
#include "../gpu26.cpp"
#include "RelayTrial.hpp"
#ifdef X5_PLUGIN_QUEUE
extern "C" int x5_plugin_uniform(VkCommandBuffer,VkPipeline,VkPipeline,VkPipelineLayout,VkDescriptorSet,
                                 VkDescriptorSet,const VkPhysicalDeviceLimits *,VkBuffer,size_t,unsigned);
extern "C" int x5_plugin_uniform_close(void);
#endif
struct UniformTrial:RelayTrial {
    void uniform(unsigned index){
        X5EdgeShape shape{};
        size_t offset=0;
        require(x5_uniform(index,&shape,&offset),"uniform selection");
        specialize(0,shape.local,VK_FALSE);
        begin();
        require(x5_relay_seed(ptr,total,index),"uniform seed");
#ifdef X5_PLUGIN_QUEUE
        require(!x5_plugin_uniform(cb,pipe,variants[0],dispatchLayout,set,second,&props.limits,
                                   buffer,total,index),"indirect plugin recording");
#else
        producer(cb);
        VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
        mb.dstAccessMask=VK_ACCESS_INDIRECT_COMMAND_READ_BIT|VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0,1,&mb,0,nullptr,0,nullptr);
        const uint32_t pc[16]={};
        vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,variants[0]);
        vkCmdPushConstants(cb,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof pc,pc);
        vkCmdDispatchIndirect(cb,buffer,offset);
#endif
        finish(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT);
        require(x5_relay_guards(ptr,total,index),"producer records or guards");
        require(x5_shape_record(&proof,ptr,X5_EDGE_BYTES,index,&shape),"indirect NumWorkgroups or local size");
        ++produced;
        clearVariants();
    }
};
int main(){
    try{
        UniformTrial t;
        t.setup();
        t.switchEngine();
        vkDestroyShaderModule(t.d,t.shader,nullptr);
        t.shader=nullptr;t.load("edge.spv",t.shader);
        for(unsigned i=0;i<X5_EDGE_N;++i)t.uniform(i);
#ifdef X5_PLUGIN_QUEUE
        require(!x5_plugin_uniform_close(),"indirect plugin lifetime");
#endif
        require(t.produced==6 && t.proof.count==6 && t.made==6,"uniform coverage");
        std::printf("{\"engine\":\"%s\",\"indirect\":6,\"records\":48,\"positions\":5079,"
                    "\"bytes\":%u,\"grid_sha256\":[%s]}\n",
                    t.dedicated()?"compute":"graphics",t.total*t.produced,t.proof.items);
        return 0;
    }catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
