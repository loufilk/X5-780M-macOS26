// SPDX-License-Identifier: MIT
#pragma once
#include "X5Relay.h"
static_assert(X5_RELAY_OFFSET+X5_RELAY_SIZE<=X5_BYTES);
static_assert(X5_RELAY_OFFSET>=X5_EDGE_BYTES && !(X5_RELAY_OFFSET&15));
struct RelayTrial:EdgeTrial {
    unsigned produced=0;
    VkSemaphore ready{};
    PFN_vkCmdDispatchIndirect indirect{};
    PFN_vkDestroySemaphore release{};
    ~RelayTrial(){
        if(ready){vkDeviceWaitIdle(d);release(d,ready,nullptr);}
    }
    void link(){
        require(dedicated() && asyncQueue && asyncBuffer,"two engines required");
        auto create=(PFN_vkCreateSemaphore)vkGetDeviceProcAddr(d,"vkCreateSemaphore");
        release=(PFN_vkDestroySemaphore)vkGetDeviceProcAddr(d,"vkDestroySemaphore");
        indirect=(PFN_vkCmdDispatchIndirect)vkGetDeviceProcAddr(d,"vkCmdDispatchIndirect");
        require(create && release && indirect,"indirect dispatch API");
        VkSemaphoreCreateInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkSemaphore tmp{};
        OK(create(d,&info,nullptr,&tmp));ready=tmp;
        vkDestroyShaderModule(d,shader,nullptr);
        shader=nullptr;load("edge.spv",shader);
    }
    void endWrites(VkCommandBuffer cmd){
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                             0,1,&barrier,0,nullptr,0,nullptr);
        OK(vkEndCommandBuffer(cmd));
    }
    void relay(unsigned index,bool computeFirst){
        uint32_t counts[8][3]={};
        makeGrid(index,counts);
        // The concurrent buffer starts with zero indirect counts. No host
        // reads or writes occur between the two queue submissions.
        memset(ptr,0xa5,total);
        require(x5_relay_seed(ptr,total,index),"invalid relay seed");
#ifdef X5_MOCK
        std::vector<uint8_t> saved(total);
        memcpy(saved.data(),ptr,total);
#endif
        const auto firstCommand=computeFirst?asyncBuffer:cb;
        const auto lastCommand=computeFirst?cb:asyncBuffer;
        OK(vkResetFences(d,1,&fence));
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        OK(vkResetCommandBuffer(firstCommand,0));
        OK(vkBeginCommandBuffer(firstCommand,&bi));
        producer(firstCommand);
        endWrites(firstCommand);
        OK(vkResetCommandBuffer(lastCommand,0));
        OK(vkBeginCommandBuffer(lastCommand,&bi));
        recordGrid(index,lastCommand,[&](unsigned m){
            indirect(lastCommand,buffer,X5_RELAY_OFFSET+32+16*m);
        });
        endWrites(lastCommand);
        VkSubmitInfo send{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        send.commandBufferCount=1;send.pCommandBuffers=&firstCommand;
        send.signalSemaphoreCount=1;send.pSignalSemaphores=&ready;
        const VkPipelineStageFlags stages=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        VkSubmitInfo receive{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        receive.commandBufferCount=1;receive.pCommandBuffers=&lastCommand;
        receive.waitSemaphoreCount=1;receive.pWaitSemaphores=&ready;receive.pWaitDstStageMask=&stages;
#if defined(__APPLE__) && defined(X5_DIRECT)
        before(d);
#endif
        OK(vkQueueSubmit(computeFirst?asyncQueue:queue,1,&send,VK_NULL_HANDLE));
        OK(vkQueueSubmit(computeFirst?queue:asyncQueue,1,&receive,fence));
        OK(vkWaitForFences(d,1,&fence,VK_TRUE,3000000000ull));
#if defined(__APPLE__) && defined(X5_DIRECT)
        after(d,3);
#endif
#ifdef X5_MOCK
        require(!memcmp(saved.data(),ptr,total),"mock executed a shader");
        ++recorded;
#else
        require(x5_relay_match(ptr,total,index) && x5_edge_record(&proof,ptr,X5_EDGE_BYTES,index),
                "indirect dispatch arguments or output differ");
#endif
        ++produced;
        clearVariants();
    }
    void setup(){
        init(true);
#if defined(_WIN32) && !defined(X5_MOCK)
        VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
        VkPhysicalDeviceProperties2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&driver};
        vkGetPhysicalDeviceProperties2(dev,&info);
        require(driver.driverID==VK_DRIVER_ID_AMD_PROPRIETARY,"native AMD reference required");
#endif
        prepare();
        vkDestroyShaderModule(d,shader,nullptr);
        shader=nullptr;load("relay.spv",shader);
        uint32_t local[]={8,1,1};
        specialize(0,local);
        pipe=variants[0];variants[0]=nullptr;made=0;
    }
    void producer(VkCommandBuffer command){
        const uint32_t args[16]={0,0,0,7,8,1,1};
        vkCmdBindDescriptorSets(command,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
        vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_COMPUTE,pipe);
        vkCmdPushConstants(command,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof args,args);
        vkCmdDispatch(command,1,1,1);
    }
#ifndef X5_MOCK
    void arguments(unsigned index){
        begin();
        require(x5_relay_seed(ptr,total,index),"seed");
        producer(cb);
        finish(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT);
        const auto p=static_cast<const uint8_t *>(ptr);
        require(x5_relay_packet(p+X5_RELAY_OFFSET,X5_RELAY_SIZE,index),"incorrect indirect records");
        for(unsigned i=0;i<total;i++)
            if(i<X5_RELAY_OFFSET || i>=X5_RELAY_OFFSET+X5_RELAY_SIZE)
                require(p[i]==0xa5,"producer exceeded its range");
        ++produced;
    }
#endif
};
