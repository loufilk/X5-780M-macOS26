// SPDX-License-Identifier: MIT
#pragma once
#include "X5Relay.h"
static_assert(X5_RELAY_OFFSET+X5_RELAY_SIZE<=X5_BYTES);
static_assert(X5_RELAY_OFFSET>=X5_EDGE_BYTES && !(X5_RELAY_OFFSET&15));
struct RelayTrial:EdgeTrial {
    unsigned produced=0;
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
