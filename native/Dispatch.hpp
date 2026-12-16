// SPDX-License-Identifier: MIT
#pragma once
#include "X5Shaders.hpp"
#if defined(_WIN32) && defined(X5_MOCK)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(__APPLE__)
#include "Provider.hpp"
#else
#error This direct path is restricted to the test ICD or the paired Darwin provider.
#endif
struct Direct {
    PFN_vkGetInstanceProcAddr entry{};
    bool attached{},wantCompute{};
    PFN_vkAllocateCommandBuffers vkAllocateCommandBuffers{};
    PFN_vkAllocateDescriptorSets vkAllocateDescriptorSets{};
    PFN_vkAllocateMemory vkAllocateMemory{};
    PFN_vkBeginCommandBuffer vkBeginCommandBuffer{};
    PFN_vkBindBufferMemory vkBindBufferMemory{};
    PFN_vkBindImageMemory vkBindImageMemory{};
    PFN_vkCmdBeginRendering vkCmdBeginRendering{};
    PFN_vkCmdBindDescriptorSets vkCmdBindDescriptorSets{};
    PFN_vkCmdBindPipeline vkCmdBindPipeline{};
    PFN_vkCmdCopyBufferToImage vkCmdCopyBufferToImage{};
    PFN_vkCmdCopyImageToBuffer vkCmdCopyImageToBuffer{};
    PFN_vkCmdDispatch vkCmdDispatch{};
    PFN_vkCmdDraw vkCmdDraw{};
    PFN_vkCmdSetScissor vkCmdSetScissor{};
    PFN_vkCmdEndRendering vkCmdEndRendering{};
    PFN_vkCmdPipelineBarrier vkCmdPipelineBarrier{};
    PFN_vkCmdPushConstants vkCmdPushConstants{};
    PFN_vkCreateBuffer vkCreateBuffer{};
    PFN_vkCreateCommandPool vkCreateCommandPool{};
    PFN_vkCreateComputePipelines vkCreateComputePipelines{};
    PFN_vkCreateDescriptorPool vkCreateDescriptorPool{};
    PFN_vkCreateDescriptorSetLayout vkCreateDescriptorSetLayout{};
    PFN_vkCreateDevice vkCreateDevice{};
    PFN_vkCreateFence vkCreateFence{};
    PFN_vkCreateGraphicsPipelines vkCreateGraphicsPipelines{};
    PFN_vkCreateImage vkCreateImage{};
    PFN_vkCreateImageView vkCreateImageView{};
    PFN_vkCreateInstance vkCreateInstance{};
    PFN_vkCreatePipelineCache vkCreatePipelineCache{};
    PFN_vkCreatePipelineLayout vkCreatePipelineLayout{};
    PFN_vkCreateShaderModule vkCreateShaderModule{};
    PFN_vkDestroyBuffer vkDestroyBuffer{};
    PFN_vkDestroyCommandPool vkDestroyCommandPool{};
    PFN_vkDestroyDescriptorPool vkDestroyDescriptorPool{};
    PFN_vkDestroyDescriptorSetLayout vkDestroyDescriptorSetLayout{};
    PFN_vkDestroyDevice vkDestroyDevice{};
    PFN_vkDestroyFence vkDestroyFence{};
    PFN_vkDestroyImage vkDestroyImage{};
    PFN_vkDestroyImageView vkDestroyImageView{};
    PFN_vkDestroyInstance vkDestroyInstance{};
    PFN_vkDestroyPipeline vkDestroyPipeline{};
    PFN_vkDestroyPipelineCache vkDestroyPipelineCache{};
    PFN_vkDestroyPipelineLayout vkDestroyPipelineLayout{};
    PFN_vkDestroyShaderModule vkDestroyShaderModule{};
    PFN_vkDeviceWaitIdle vkDeviceWaitIdle{};
    PFN_vkEndCommandBuffer vkEndCommandBuffer{};
    PFN_vkEnumeratePhysicalDevices vkEnumeratePhysicalDevices{};
    PFN_vkFreeMemory vkFreeMemory{};
    PFN_vkGetBufferMemoryRequirements vkGetBufferMemoryRequirements{};
    PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr{};
    PFN_vkGetDeviceQueue vkGetDeviceQueue{};
    PFN_vkGetImageMemoryRequirements vkGetImageMemoryRequirements{};
    PFN_vkGetPhysicalDeviceFeatures2 vkGetPhysicalDeviceFeatures2{};
    PFN_vkGetPhysicalDeviceFormatProperties vkGetPhysicalDeviceFormatProperties{};
    PFN_vkGetPhysicalDeviceMemoryProperties vkGetPhysicalDeviceMemoryProperties{};
    PFN_vkGetPhysicalDeviceProperties vkGetPhysicalDeviceProperties{};
    PFN_vkGetPhysicalDeviceProperties2 vkGetPhysicalDeviceProperties2{};
    PFN_vkGetPhysicalDeviceQueueFamilyProperties vkGetPhysicalDeviceQueueFamilyProperties{};
    PFN_vkGetPipelineCacheData vkGetPipelineCacheData{};
    PFN_vkMapMemory vkMapMemory{};
    PFN_vkQueueSubmit vkQueueSubmit{};
    PFN_vkResetCommandBuffer vkResetCommandBuffer{};
    PFN_vkResetFences vkResetFences{};
    PFN_vkUnmapMemory vkUnmapMemory{};
    PFN_vkUpdateDescriptorSets vkUpdateDescriptorSets{};
    PFN_vkWaitForFences vkWaitForFences{};
#if defined(_WIN32)
    void open(int argc,wchar_t **argv){
        SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
        const char *env=getenv("RADV_DARWIN_MOCK");
        require(argc==3 && env && !strcmp(env,"1") && AddDllDirectory(argv[2]),"explicit fixture");
        wantCompute=getenv("X5_TEST_COMPUTE")!=nullptr;
        HMODULE dll=LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        require(dll,"load test ICD");
        entry=(PFN_vkGetInstanceProcAddr)GetProcAddress(dll,"vk_icdGetInstanceProcAddr");
        require(entry,"ICD");
        vkCreateInstance=(PFN_vkCreateInstance)entry(nullptr,"vkCreateInstance");
        require(vkCreateInstance,"vkCreateInstance");
    }
#elif defined(__APPLE__)
    x5probe::Provider image{};
    x5probe::Session snapshot{};
    uint64_t first[X5_PROGRESS_LEN]{},previous[X5_PROGRESS_LEN]{};
    unsigned verified{};
    void open(int argc,char **argv){
        wantCompute=argc==2 && !strcmp(argv[1],"--native-compute");
        bool graphics=argc==2 && !strcmp(argv[1],"--native-render");
#ifdef X5_EDGES
        wantCompute=wantCompute || (argc==2 && !strcmp(argv[1],"--edges-compute"));
        graphics=graphics || (argc==2 && !strcmp(argv[1],"--edges-graphics"));
#endif
#ifdef X5_RELAY
        wantCompute=wantCompute || (argc==2 && (!strcmp(argv[1],"--graphics-first") || !strcmp(argv[1],"--compute-first")));
#endif
        require(wantCompute || graphics,"explicit native render required");
        require(image.load(),"sibling ICD");
        entry=(PFN_vkGetInstanceProcAddr)image.symbol("vk_icdGetInstanceProcAddr");
        require(entry && snapshot.load(image),"required provider functions");
        vkCreateInstance=(PFN_vkCreateInstance)entry(nullptr,"vkCreateInstance");
        require(vkCreateInstance,"vkCreateInstance");
    }
    void before(VkDevice d){
        uint64_t a[X5_PROGRESS_LEN]{};
        require(!snapshot(d,a,X5_PROGRESS_LEN) && x5_progress_valid(a),"initial GPU counters");
        require(!verified || x5_progress_follows(previous,a),"render counters regressed");
        if(!verified)memcpy(first,a,sizeof a);
        memcpy(previous,a,sizeof a);
    }
    void after(VkDevice d,unsigned mask){
        uint64_t a[X5_PROGRESS_LEN]{};
        require(!snapshot(d,a,X5_PROGRESS_LEN) && x5_progress_proves(previous,a,mask),"unconfirmed graphics queue");
        memcpy(previous,a,sizeof a);
        ++verified;
    }
#endif
    void bind_instance(VkInstance i){
        vkCreateDevice=(PFN_vkCreateDevice)entry(i,"vkCreateDevice"); require(vkCreateDevice,"vkCreateDevice");
        vkDestroyInstance=(PFN_vkDestroyInstance)entry(i,"vkDestroyInstance"); require(vkDestroyInstance,"vkDestroyInstance");
        vkEnumeratePhysicalDevices=(PFN_vkEnumeratePhysicalDevices)entry(i,"vkEnumeratePhysicalDevices"); require(vkEnumeratePhysicalDevices,"vkEnumeratePhysicalDevices");
        vkGetDeviceProcAddr=(PFN_vkGetDeviceProcAddr)entry(i,"vkGetDeviceProcAddr"); require(vkGetDeviceProcAddr,"vkGetDeviceProcAddr");
        vkGetPhysicalDeviceFeatures2=(PFN_vkGetPhysicalDeviceFeatures2)entry(i,"vkGetPhysicalDeviceFeatures2"); require(vkGetPhysicalDeviceFeatures2,"vkGetPhysicalDeviceFeatures2");
        vkGetPhysicalDeviceFormatProperties=(PFN_vkGetPhysicalDeviceFormatProperties)entry(i,"vkGetPhysicalDeviceFormatProperties"); require(vkGetPhysicalDeviceFormatProperties,"vkGetPhysicalDeviceFormatProperties");
        vkGetPhysicalDeviceMemoryProperties=(PFN_vkGetPhysicalDeviceMemoryProperties)entry(i,"vkGetPhysicalDeviceMemoryProperties"); require(vkGetPhysicalDeviceMemoryProperties,"vkGetPhysicalDeviceMemoryProperties");
        vkGetPhysicalDeviceProperties=(PFN_vkGetPhysicalDeviceProperties)entry(i,"vkGetPhysicalDeviceProperties"); require(vkGetPhysicalDeviceProperties,"vkGetPhysicalDeviceProperties");
        vkGetPhysicalDeviceProperties2=(PFN_vkGetPhysicalDeviceProperties2)entry(i,"vkGetPhysicalDeviceProperties2"); require(vkGetPhysicalDeviceProperties2,"vkGetPhysicalDeviceProperties2");
        vkGetPhysicalDeviceQueueFamilyProperties=(PFN_vkGetPhysicalDeviceQueueFamilyProperties)entry(i,"vkGetPhysicalDeviceQueueFamilyProperties"); require(vkGetPhysicalDeviceQueueFamilyProperties,"vkGetPhysicalDeviceQueueFamilyProperties");
    }
    void bind_device(VkDevice d){
        vkAllocateCommandBuffers=(PFN_vkAllocateCommandBuffers)vkGetDeviceProcAddr(d,"vkAllocateCommandBuffers"); require(vkAllocateCommandBuffers,"vkAllocateCommandBuffers");
        vkAllocateDescriptorSets=(PFN_vkAllocateDescriptorSets)vkGetDeviceProcAddr(d,"vkAllocateDescriptorSets"); require(vkAllocateDescriptorSets,"vkAllocateDescriptorSets");
        vkAllocateMemory=(PFN_vkAllocateMemory)vkGetDeviceProcAddr(d,"vkAllocateMemory"); require(vkAllocateMemory,"vkAllocateMemory");
        vkBeginCommandBuffer=(PFN_vkBeginCommandBuffer)vkGetDeviceProcAddr(d,"vkBeginCommandBuffer"); require(vkBeginCommandBuffer,"vkBeginCommandBuffer");
        vkBindBufferMemory=(PFN_vkBindBufferMemory)vkGetDeviceProcAddr(d,"vkBindBufferMemory"); require(vkBindBufferMemory,"vkBindBufferMemory");
        vkBindImageMemory=(PFN_vkBindImageMemory)vkGetDeviceProcAddr(d,"vkBindImageMemory"); require(vkBindImageMemory,"vkBindImageMemory");
        vkCmdBeginRendering=(PFN_vkCmdBeginRendering)vkGetDeviceProcAddr(d,"vkCmdBeginRendering"); require(vkCmdBeginRendering,"vkCmdBeginRendering");
        vkCmdBindDescriptorSets=(PFN_vkCmdBindDescriptorSets)vkGetDeviceProcAddr(d,"vkCmdBindDescriptorSets"); require(vkCmdBindDescriptorSets,"vkCmdBindDescriptorSets");
        vkCmdBindPipeline=(PFN_vkCmdBindPipeline)vkGetDeviceProcAddr(d,"vkCmdBindPipeline"); require(vkCmdBindPipeline,"vkCmdBindPipeline");
        vkCmdCopyBufferToImage=(PFN_vkCmdCopyBufferToImage)vkGetDeviceProcAddr(d,"vkCmdCopyBufferToImage"); require(vkCmdCopyBufferToImage,"vkCmdCopyBufferToImage");
        vkCmdCopyImageToBuffer=(PFN_vkCmdCopyImageToBuffer)vkGetDeviceProcAddr(d,"vkCmdCopyImageToBuffer"); require(vkCmdCopyImageToBuffer,"vkCmdCopyImageToBuffer");
        vkCmdDispatch=(PFN_vkCmdDispatch)vkGetDeviceProcAddr(d,"vkCmdDispatch"); require(vkCmdDispatch,"vkCmdDispatch");
        vkCmdSetScissor=(PFN_vkCmdSetScissor)vkGetDeviceProcAddr(d,"vkCmdSetScissor"); require(vkCmdSetScissor,"vkCmdSetScissor");
        vkCmdDraw=(PFN_vkCmdDraw)vkGetDeviceProcAddr(d,"vkCmdDraw"); require(vkCmdDraw,"vkCmdDraw");
        vkCmdEndRendering=(PFN_vkCmdEndRendering)vkGetDeviceProcAddr(d,"vkCmdEndRendering"); require(vkCmdEndRendering,"vkCmdEndRendering");
        vkCmdPipelineBarrier=(PFN_vkCmdPipelineBarrier)vkGetDeviceProcAddr(d,"vkCmdPipelineBarrier"); require(vkCmdPipelineBarrier,"vkCmdPipelineBarrier");
        vkCmdPushConstants=(PFN_vkCmdPushConstants)vkGetDeviceProcAddr(d,"vkCmdPushConstants"); require(vkCmdPushConstants,"vkCmdPushConstants");
        vkCreateBuffer=(PFN_vkCreateBuffer)vkGetDeviceProcAddr(d,"vkCreateBuffer"); require(vkCreateBuffer,"vkCreateBuffer");
        vkCreateCommandPool=(PFN_vkCreateCommandPool)vkGetDeviceProcAddr(d,"vkCreateCommandPool"); require(vkCreateCommandPool,"vkCreateCommandPool");
        vkCreateComputePipelines=(PFN_vkCreateComputePipelines)vkGetDeviceProcAddr(d,"vkCreateComputePipelines"); require(vkCreateComputePipelines,"vkCreateComputePipelines");
        vkCreateDescriptorPool=(PFN_vkCreateDescriptorPool)vkGetDeviceProcAddr(d,"vkCreateDescriptorPool"); require(vkCreateDescriptorPool,"vkCreateDescriptorPool");
        vkCreateDescriptorSetLayout=(PFN_vkCreateDescriptorSetLayout)vkGetDeviceProcAddr(d,"vkCreateDescriptorSetLayout"); require(vkCreateDescriptorSetLayout,"vkCreateDescriptorSetLayout");
        vkCreateFence=(PFN_vkCreateFence)vkGetDeviceProcAddr(d,"vkCreateFence"); require(vkCreateFence,"vkCreateFence");
        vkCreateGraphicsPipelines=(PFN_vkCreateGraphicsPipelines)vkGetDeviceProcAddr(d,"vkCreateGraphicsPipelines"); require(vkCreateGraphicsPipelines,"vkCreateGraphicsPipelines");
        vkCreateImage=(PFN_vkCreateImage)vkGetDeviceProcAddr(d,"vkCreateImage"); require(vkCreateImage,"vkCreateImage");
        vkCreateImageView=(PFN_vkCreateImageView)vkGetDeviceProcAddr(d,"vkCreateImageView"); require(vkCreateImageView,"vkCreateImageView");
        vkCreatePipelineCache=(PFN_vkCreatePipelineCache)vkGetDeviceProcAddr(d,"vkCreatePipelineCache"); require(vkCreatePipelineCache,"vkCreatePipelineCache");
        vkCreatePipelineLayout=(PFN_vkCreatePipelineLayout)vkGetDeviceProcAddr(d,"vkCreatePipelineLayout"); require(vkCreatePipelineLayout,"vkCreatePipelineLayout");
        vkCreateShaderModule=(PFN_vkCreateShaderModule)vkGetDeviceProcAddr(d,"vkCreateShaderModule"); require(vkCreateShaderModule,"vkCreateShaderModule");
        vkDestroyBuffer=(PFN_vkDestroyBuffer)vkGetDeviceProcAddr(d,"vkDestroyBuffer"); require(vkDestroyBuffer,"vkDestroyBuffer");
        vkDestroyCommandPool=(PFN_vkDestroyCommandPool)vkGetDeviceProcAddr(d,"vkDestroyCommandPool"); require(vkDestroyCommandPool,"vkDestroyCommandPool");
        vkDestroyDescriptorPool=(PFN_vkDestroyDescriptorPool)vkGetDeviceProcAddr(d,"vkDestroyDescriptorPool"); require(vkDestroyDescriptorPool,"vkDestroyDescriptorPool");
        vkDestroyDescriptorSetLayout=(PFN_vkDestroyDescriptorSetLayout)vkGetDeviceProcAddr(d,"vkDestroyDescriptorSetLayout"); require(vkDestroyDescriptorSetLayout,"vkDestroyDescriptorSetLayout");
        vkDestroyDevice=(PFN_vkDestroyDevice)vkGetDeviceProcAddr(d,"vkDestroyDevice"); require(vkDestroyDevice,"vkDestroyDevice");
        vkDestroyFence=(PFN_vkDestroyFence)vkGetDeviceProcAddr(d,"vkDestroyFence"); require(vkDestroyFence,"vkDestroyFence");
        vkDestroyImage=(PFN_vkDestroyImage)vkGetDeviceProcAddr(d,"vkDestroyImage"); require(vkDestroyImage,"vkDestroyImage");
        vkDestroyImageView=(PFN_vkDestroyImageView)vkGetDeviceProcAddr(d,"vkDestroyImageView"); require(vkDestroyImageView,"vkDestroyImageView");
        vkDestroyPipeline=(PFN_vkDestroyPipeline)vkGetDeviceProcAddr(d,"vkDestroyPipeline"); require(vkDestroyPipeline,"vkDestroyPipeline");
        vkDestroyPipelineCache=(PFN_vkDestroyPipelineCache)vkGetDeviceProcAddr(d,"vkDestroyPipelineCache"); require(vkDestroyPipelineCache,"vkDestroyPipelineCache");
        vkDestroyPipelineLayout=(PFN_vkDestroyPipelineLayout)vkGetDeviceProcAddr(d,"vkDestroyPipelineLayout"); require(vkDestroyPipelineLayout,"vkDestroyPipelineLayout");
        vkDestroyShaderModule=(PFN_vkDestroyShaderModule)vkGetDeviceProcAddr(d,"vkDestroyShaderModule"); require(vkDestroyShaderModule,"vkDestroyShaderModule");
        vkDeviceWaitIdle=(PFN_vkDeviceWaitIdle)vkGetDeviceProcAddr(d,"vkDeviceWaitIdle"); require(vkDeviceWaitIdle,"vkDeviceWaitIdle");
        vkEndCommandBuffer=(PFN_vkEndCommandBuffer)vkGetDeviceProcAddr(d,"vkEndCommandBuffer"); require(vkEndCommandBuffer,"vkEndCommandBuffer");
        vkFreeMemory=(PFN_vkFreeMemory)vkGetDeviceProcAddr(d,"vkFreeMemory"); require(vkFreeMemory,"vkFreeMemory");
        vkGetBufferMemoryRequirements=(PFN_vkGetBufferMemoryRequirements)vkGetDeviceProcAddr(d,"vkGetBufferMemoryRequirements"); require(vkGetBufferMemoryRequirements,"vkGetBufferMemoryRequirements");
        vkGetDeviceQueue=(PFN_vkGetDeviceQueue)vkGetDeviceProcAddr(d,"vkGetDeviceQueue"); require(vkGetDeviceQueue,"vkGetDeviceQueue");
        vkGetImageMemoryRequirements=(PFN_vkGetImageMemoryRequirements)vkGetDeviceProcAddr(d,"vkGetImageMemoryRequirements"); require(vkGetImageMemoryRequirements,"vkGetImageMemoryRequirements");
        vkGetPipelineCacheData=(PFN_vkGetPipelineCacheData)vkGetDeviceProcAddr(d,"vkGetPipelineCacheData"); require(vkGetPipelineCacheData,"vkGetPipelineCacheData");
        vkMapMemory=(PFN_vkMapMemory)vkGetDeviceProcAddr(d,"vkMapMemory"); require(vkMapMemory,"vkMapMemory");
        vkQueueSubmit=(PFN_vkQueueSubmit)vkGetDeviceProcAddr(d,"vkQueueSubmit"); require(vkQueueSubmit,"vkQueueSubmit");
        vkResetCommandBuffer=(PFN_vkResetCommandBuffer)vkGetDeviceProcAddr(d,"vkResetCommandBuffer"); require(vkResetCommandBuffer,"vkResetCommandBuffer");
        vkResetFences=(PFN_vkResetFences)vkGetDeviceProcAddr(d,"vkResetFences"); require(vkResetFences,"vkResetFences");
        vkUnmapMemory=(PFN_vkUnmapMemory)vkGetDeviceProcAddr(d,"vkUnmapMemory"); require(vkUnmapMemory,"vkUnmapMemory");
        vkUpdateDescriptorSets=(PFN_vkUpdateDescriptorSets)vkGetDeviceProcAddr(d,"vkUpdateDescriptorSets"); require(vkUpdateDescriptorSets,"vkUpdateDescriptorSets");
        vkWaitForFences=(PFN_vkWaitForFences)vkGetDeviceProcAddr(d,"vkWaitForFences"); require(vkWaitForFences,"vkWaitForFences");
        attached=true;
    }
};
