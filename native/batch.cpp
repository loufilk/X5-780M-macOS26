// SPDX-License-Identifier: MIT
// Vendor Vulkan reference only. Twelve submissions, one final host wait.
#define X5_TRIAL_LIBRARY
#define X5_EDGES
#define X5_EDGE_PROOF
#define X5_AIR
#include "../gpu26.cpp"
#include "RelayTrial.hpp"

struct Batch:RelayTrial {
    static constexpr unsigned n=X5_EDGE_N;
    VkCommandBuffer send[n]{},receive[n]{};
    VkSemaphore step[2*n-1]{};
    VkPipeline saved[n][8]{};
    VkBuffer copy{};
    VkDeviceMemory memory{};
    void *mapped{};
    ~Batch(){
        if(!d)return;
        vkDeviceWaitIdle(d);
        if(mapped)vkUnmapMemory(d,memory);
        if(copy)vkDestroyBuffer(d,copy,nullptr);
        if(memory)vkFreeMemory(d,memory,nullptr);
        for(auto sem:step)if(sem)vkDestroySemaphore(d,sem,nullptr);
        for(auto &row:saved)for(auto p:row)if(p)vkDestroyPipeline(d,p,nullptr);
    }
    void open(bool reverse){
        setup();link();
        require(props.vendorID==0x1002 && props.deviceID==0x1900 && queue!=asyncQueue,"device");
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size=n*total;bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        OK(vkCreateBuffer(d,&bi,nullptr,&copy));
        VkMemoryRequirements req{};vkGetBufferMemoryRequirements(d,copy,&req);
        VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        mi.allocationSize=req.size;
        mi.memoryTypeIndex=type(req,VK_MEMORY_PROPERTY_HOST_COHERENT_BIT|VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
        OK(vkAllocateMemory(d,&mi,nullptr,&memory));
        OK(vkBindBufferMemory(d,copy,memory,0));
        OK(vkMapMemory(d,memory,0,bi.size,0,&mapped));
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for(auto &sem:step)OK(vkCreateSemaphore(d,&si,nullptr,&sem));
        VkCommandBufferAllocateInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ci.commandBufferCount=n;ci.commandPool=reverse?asyncPool:pool;
        OK(vkAllocateCommandBuffers(d,&ci,send));
        ci.commandPool=reverse?pool:asyncPool;
        OK(vkAllocateCommandBuffers(d,&ci,receive));
        for(unsigned i=0;i<n;i++)record(i);
        require(commands==24,"indirect dispatch count");
    }
    void record(unsigned i){
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        auto a=send[i],b=receive[i];
        OK(vkBeginCommandBuffer(a,&bi));
        require(x5_relay_seed(ptr,total,i),"seed");
        // Disjoint writes. Zero all indirect counts on the device for every shape.
        vkCmdFillBuffer(a,buffer,0,X5_RELAY_OFFSET,0xa5a5a5a5);
        vkCmdUpdateBuffer(a,buffer,X5_RELAY_OFFSET,X5_RELAY_SIZE,
                          static_cast<const uint8_t *>(ptr)+X5_RELAY_OFFSET);
        vkCmdFillBuffer(a,buffer,X5_RELAY_OFFSET+X5_RELAY_SIZE,VK_WHOLE_SIZE,0xa5a5a5a5);
        VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        mb.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(a,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0,1,&mb,0,nullptr,0,nullptr);
        producer(a);
        OK(vkEndCommandBuffer(a));
        uint32_t sizes[8][3]={};
        makeGrid(i,sizes);
        OK(vkBeginCommandBuffer(b,&bi));
        recordGrid(i,b,[&](unsigned m){indirect(b,buffer,X5_RELAY_OFFSET+32+16*m);});
        // Pipelines referenced by pending commands cannot be destroyed.
        for(unsigned m=0;m<8;m++)std::swap(saved[i][m],variants[m]);
        mb.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;mb.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(b,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0,1,&mb,0,nullptr,0,nullptr);
        VkBufferCopy region{0,i*total,total};vkCmdCopyBuffer(b,buffer,copy,1,&region);
        mb.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;mb.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(b,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                             0,1,&mb,0,nullptr,0,nullptr);
        OK(vkEndCommandBuffer(b));
    }
    void execute(unsigned cycle,bool reverse){
        memset(mapped,cycle+1,n*total);
        OK(vkResetFences(d,1,&fence));
        for(unsigned k=0;k<2*n;k++){
            const bool last=k+1==2*n;
            VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            const VkPipelineStageFlags stage=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
            info.commandBufferCount=1;
            info.pCommandBuffers=(k&1)?&receive[k/2]:&send[k/2];
            if(k){info.waitSemaphoreCount=1;info.pWaitSemaphores=&step[k-1];info.pWaitDstStageMask=&stage;}
            if(!last){info.signalSemaphoreCount=1;info.pSignalSemaphores=&step[k];}
            OK(vkQueueSubmit((reverse!=bool(k&1))?asyncQueue:queue,1,&info,last?fence:VK_NULL_HANDLE));
        }
        OK(vkWaitForFences(d,1,&fence,VK_TRUE,3000000000ull));
        proof={};
        for(unsigned i=0;i<n;i++){
            auto p=static_cast<const uint8_t *>(mapped)+i*total;
            require(x5_relay_match(p,total,i) && x5_edge_record(&proof,p,X5_EDGE_BYTES,i),"readback");
        }
        require(proof.count==n,"proof");
        std::printf("{\"batch\":%u,\"reverse\":%u,\"digests\":[%s]}\n",cycle,unsigned(reverse),proof.items);
    }
};
int main(int argc,char **argv){
    try{
        require(argc==2 && !strcmp(argv[1],"--run-vulkan"),"explicit reference run required");
        uint32_t driver=0;
        for(unsigned i=0;i<2;i++){
            Batch b;b.open(i);
            require(!i || driver==b.props.driverVersion,"driver changed");
            driver=b.props.driverVersion;
            for(unsigned j=0;j<64;j++)b.execute(j+i*64,i);
        }
        std::printf("{\"device\":\"1002:1900\",\"driver_version\":%u}\n",driver);
        return 0;
    }catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
