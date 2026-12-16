// SPDX-License-Identifier: MIT
#pragma once
#include "Volume.h"
#include "X5BlitTrial.h"
#ifdef X5_PLANE_PLUGIN
#ifndef X5_REFERENCE
#error Windows hardware control only
#endif
extern "C" int x5_plugin_begin(VkDevice,VkQueue,uint32_t,VkCommandBuffer *,PFN_vkGetDeviceProcAddr);
extern "C" int x5_plugin_planes(VkCommandBuffer,VkImage,VkBuffer,unsigned);
extern "C" int x5_plugin_submit(VkQueue,VkCommandBuffer);
extern "C" int x5_plugin_planes_close();
#endif
namespace x5volume {
struct Counts { uint32_t payload=0,preserved=0; };
static int run(VkPhysicalDevice p,VkDevice d,VkQueue queue,uint32_t q,PFN_vkGetDeviceProcAddr get,
               const VkPhysicalDeviceMemoryProperties &types,unsigned test,Counts &counts){
#define VOL_GET(name) auto name=(PFN_##name)get(d,#name); if(!name)return 1
    VOL_GET(vkCreateBuffer);VOL_GET(vkGetBufferMemoryRequirements);VOL_GET(vkBindBufferMemory);
    VOL_GET(vkCreateImage);VOL_GET(vkGetImageMemoryRequirements);VOL_GET(vkBindImageMemory);
    VOL_GET(vkAllocateMemory);VOL_GET(vkMapMemory);VOL_GET(vkFlushMappedMemoryRanges);
    VOL_GET(vkInvalidateMappedMemoryRanges);VOL_GET(vkUnmapMemory);VOL_GET(vkDestroyBuffer);
    VOL_GET(vkDestroyImage);VOL_GET(vkFreeMemory);VOL_GET(vkCmdPipelineBarrier);
    VOL_GET(vkDestroyFence);VOL_GET(vkDestroyCommandPool);
#ifndef X5_PLANE_PLUGIN
    VOL_GET(vkCreateFence);VOL_GET(vkWaitForFences);VOL_GET(vkQueueSubmit);
    VOL_GET(vkCreateCommandPool);VOL_GET(vkAllocateCommandBuffers);
    VOL_GET(vkBeginCommandBuffer);VOL_GET(vkEndCommandBuffer);
    VOL_GET(vkCmdCopyBufferToImage);VOL_GET(vkCmdCopyImageToBuffer);
#endif
#undef VOL_GET
    if(!p || test>=X5_PLANE_COUNT)return 1;
    const auto spec=x5_plane(test);
    VkBuffer buf{};
    VkImage image{};
    VkDeviceMemory host{},local{};
    VkFence fence{};
    VkCommandPool pool{};
    void *mapped=nullptr;
    bool pending=false;
    auto allocate=[&](VkMemoryRequirements r,VkMemoryPropertyFlags want,VkDeviceMemory *out){
        for(uint32_t i=0;i<types.memoryTypeCount;++i){
            if((r.memoryTypeBits&(1u<<i)) && (types.memoryTypes[i].propertyFlags&want)==want){
                VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                a.allocationSize=r.size;a.memoryTypeIndex=i;
                return vkAllocateMemory(d,&a,nullptr,out);
            }
        }
        return VK_ERROR_FEATURE_NOT_PRESENT;
    };
    auto work=[&]()->int{
        VkBufferCreateInfo b{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        b.size=X5_PLANE_BUFFER;b.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        OK(vkCreateBuffer(d,&b,nullptr,&buf));
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(d,buf,&req);
        OK(allocate(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,&host));
        OK(vkBindBufferMemory(d,buf,host,0));
        OK(vkMapMemory(d,host,0,VK_WHOLE_SIZE,0,&mapped));
        VkImageCreateInfo i{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        i.imageType=spec.volume?VK_IMAGE_TYPE_3D:VK_IMAGE_TYPE_2D;
        i.format=spec.format;i.extent={27,23,spec.volume?9u:1u};i.mipLevels=2;
        i.arrayLayers=spec.volume?1:4;i.samples=VK_SAMPLE_COUNT_1_BIT;
        i.usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
        OK(vkCreateImage(d,&i,nullptr,&image));
        vkGetImageMemoryRequirements(d,image,&req);
        OK(allocate(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,&local));
        OK(vkBindImageMemory(d,image,local,0));
        uint8_t expected[X5_PLANE_BUFFER];
        memset(expected,0xcd,sizeof expected);
        uint32_t payload=0;
        for(unsigned z=0;z<3;++z)for(unsigned y=0;y<spec.rows;++y){
            auto *src=expected+X5_SRC+(z*spec.srcRows+y)*spec.srcPitch;
            for(unsigned x=0;x<spec.active;++x)
                src[x]=uint8_t(17*test+z*79+y*41+x*23);
            if(spec.aspect==2){
                for(unsigned x=0;x<13;++x){
                    float depth=float(1+z*143+y*13+x)/512.0f;
                    memcpy(src+x*4,&depth,4);
                }
            }
            payload+=spec.active;
        }
        uint8_t metal[X5_BLIT_LENGTH];
        static_assert(sizeof expected==sizeof metal);
        if(x5_blit_pattern(metal,sizeof metal,test,0)!=payload || memcmp(metal,expected,sizeof metal))return 7;
        memcpy(mapped,expected,sizeof expected);
        for(unsigned z=0;z<3;++z)for(unsigned y=0;y<spec.rows;++y)
            memcpy(expected+X5_DST+(z*spec.dstRows+y)*spec.dstPitch,
                   expected+X5_SRC+(z*spec.srcRows+y)*spec.srcPitch,spec.active);
        VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
        range.memory=host;range.size=VK_WHOLE_SIZE;
        OK(vkFlushMappedMemoryRanges(d,1,&range));
        VkCommandBuffer cb{};
#ifdef X5_PLANE_PLUGIN
        if(x5_plugin_begin(d,queue,q,&cb,get) || !cb || x5_plugin_planes(cb,image,buf,test))return 11;
#else
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.queueFamilyIndex=q;
        OK(vkCreateCommandPool(d,&poolInfo,nullptr,&pool));
        VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        a.commandPool=pool;a.commandBufferCount=1;
        OK(vkAllocateCommandBuffers(d,&a,&cb));
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        OK(vkBeginCommandBuffer(cb,&begin));
        auto transition=[&](bool upload){
            VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            barrier.srcAccessMask=upload?0:VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask=upload?VK_ACCESS_TRANSFER_WRITE_BIT:VK_ACCESS_TRANSFER_READ_BIT;
            barrier.oldLayout=upload?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.newLayout=upload?VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
            barrier.image=image;
            barrier.subresourceRange={spec.aspect==1?1u:6u,0,2,0,i.arrayLayers};
            vkCmdPipelineBarrier(cb,upload?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&barrier);
        };
        VkBufferImageCopy region{};
        region.bufferOffset=X5_SRC;
        region.bufferRowLength=spec.srcPitch/spec.bytes*spec.block;
        region.bufferImageHeight=spec.srcRows*spec.block;
        region.imageSubresource={spec.aspect,1,spec.volume?0u:1u,spec.volume?1u:3u};
        region.imageOffset={0,0,spec.volume?1:0};
        region.imageExtent={13,11,spec.volume?3u:1u};
        transition(true);
        vkCmdCopyBufferToImage(cb,buf,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&region);
        transition(false);
        region.bufferOffset=X5_DST;
        region.bufferRowLength=spec.dstPitch/spec.bytes*spec.block;
        region.bufferImageHeight=spec.dstRows*spec.block;
        vkCmdCopyImageToBuffer(cb,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,buf,1,&region);
#endif
        VkMemoryBarrier hostBarrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        hostBarrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;hostBarrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&hostBarrier,0,nullptr,0,nullptr);
#ifdef X5_PLANE_PLUGIN
        pending=true;
        if(x5_plugin_submit(queue,cb))return 11;
#else
        OK(vkEndCommandBuffer(cb));
        VkFenceCreateInfo f{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        OK(vkCreateFence(d,&f,nullptr,&fence));
        VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        s.commandBufferCount=1;s.pCommandBuffers=&cb;
        OK(vkQueueSubmit(queue,1,&s,fence));
        pending=true;
        OK(vkWaitForFences(d,1,&fence,VK_TRUE,2000000000ull));
#endif
        pending=false;
        OK(vkInvalidateMappedMemoryRanges(d,1,&range));
        for(unsigned n=0;n<sizeof expected;++n){
            if(static_cast<const uint8_t *>(mapped)[n]!=expected[n]){
                fprintf(stderr,"Plane %u first mismatch at byte %u\n",test,n);
                return 7;
            }
        }
        if(!x5_blit_matches(static_cast<const uint8_t *>(mapped),sizeof expected,test))return 7;
        counts.payload+=payload;
        counts.preserved+=sizeof expected-payload;
        return 0;
    };
    const int rc=work();
    if(pending)return 9; // Stop without freeing resources that may still be in use.
    if(fence)vkDestroyFence(d,fence,nullptr);
    if(pool)vkDestroyCommandPool(d,pool,nullptr);
    if(mapped)vkUnmapMemory(d,host);
    if(image)vkDestroyImage(d,image,nullptr);
    if(buf)vkDestroyBuffer(d,buf,nullptr);
    if(local)vkFreeMemory(d,local,nullptr);
    if(host)vkFreeMemory(d,host,nullptr);
    return rc;
}
}
