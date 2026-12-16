// Offscreen reference. X5_DIRECT binds only a paired ICD and checked shaders.
#ifdef X5_DIRECT
#define VK_NO_PROTOTYPES
#define X5_AIR
#endif
#include <vulkan/vulkan.h>
#ifdef X5_PLUGIN_QUEUE
extern "C" int x5_plugin_begin(VkDevice,VkQueue,uint32_t,VkCommandBuffer *,PFN_vkGetDeviceProcAddr);
extern "C" int x5_plugin_submit(VkQueue,VkCommandBuffer);
extern "C" int x5_plugin_close(void);
extern "C" int x5_plugin_transfer(VkCommandBuffer,VkImage,VkBuffer,uint32_t,uint32_t,size_t,size_t,size_t,uint32_t);
extern "C" int x5_plugin_read(VkCommandBuffer,VkImage,VkBuffer,uint32_t,uint32_t,size_t,size_t,uint32_t);
extern "C" int x5_plugin_dispatch(VkCommandBuffer,VkPipeline,VkPipelineLayout,VkDescriptorSet,
                                  VkDescriptorSet,const VkPhysicalDeviceLimits *,uint32_t,int);
extern "C" int x5_plugin_draw(VkCommandBuffer,uint32_t);
extern "C" int x5_plugin_clip(VkCommandBuffer,VkPipeline,uint32_t,uint32_t,const VkRect2D *);
#endif
#include <array>
#include <utility>
#include <cstdlib>
#include <vector>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include "X5Spirv.h"
#include "X5Readback.h"
#include "X5Wave.h"
#define OK(expr) do{ VkResult rc=(expr); if(rc!=VK_SUCCESS){std::fprintf(stderr,"VkResult %d\n",int(rc));throw std::runtime_error(#expr);} }while(0)
static void require(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
#ifdef X5_DIRECT
#include "native/Dispatch.hpp"
struct Trial : Direct {
#else
struct Trial {
#endif
#ifdef X5_AIR
    static constexpr bool translated=true;
#else
    static constexpr bool translated=false;
#endif
    static constexpr unsigned words=8192,width=X5_WIDTH,height=X5_HEIGHT,bytes=X5_BYTES;
    static constexpr unsigned total=3*bytes;
    unsigned shaded=0,guards=0,returned=0;
    static_assert(bytes>=words*8);
    VkShaderModule vert{},frag{};
    VkPipelineCache cache{};
    VkImage image{};VkImageView view{};VkDeviceMemory pixels{};
    VkInstance inst{};VkPhysicalDevice dev{};VkDevice d{};VkQueue queue{};
    VkCommandPool pool{};VkCommandBuffer cb{};VkFence fence{};
    VkBuffer buffer{};VkDeviceMemory mem{};void *ptr{};
    VkDescriptorSetLayout desc{};VkDescriptorPool descriptors{};VkDescriptorSet set{};
    VkPipelineLayout layout{};VkShaderModule shader{};VkPipeline pipe{};
    VkPhysicalDeviceSubgroupSizeControlProperties sub{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_PROPERTIES};
    VkPhysicalDeviceProperties props{};
    bool control=false;
    VkQueue asyncQueue{};
#ifdef X5_PLUGIN_QUEUE
    VkPipelineLayout dispatchLayout{};
    VkDescriptorSet second{};
    uint32_t family{},asyncFamily{};
#endif
    VkCommandBuffer asyncBuffer{};
    VkCommandPool asyncPool{};
    bool dedicated() const {
#ifdef X5_DIRECT
        return wantCompute;
#elif defined(X5_AIR)
        return getenv("X5_TEST_COMPUTE")!=nullptr;
#else
        return false;
#endif
    }
    void switchEngine(){
        if(!dedicated())return;
        std::swap(queue,asyncQueue);
#ifdef X5_PLUGIN_QUEUE
        std::swap(family,asyncFamily);
#else
        std::swap(cb,asyncBuffer);
#endif
    }
    ~Trial(){
#ifdef X5_DIRECT
        if(d && !attached){
            if(vkDestroyDevice)vkDestroyDevice(d,nullptr);
            d=nullptr;
        }
        if(!vkDestroyInstance)return;
#endif
        if(d){
            vkDeviceWaitIdle(d);
            if(fence)vkDestroyFence(d,fence,nullptr);
            if(asyncPool)vkDestroyCommandPool(d,asyncPool,nullptr);
            if(pool)vkDestroyCommandPool(d,pool,nullptr);
            vkDestroyPipeline(d,pipe,nullptr);
            vkDestroyImageView(d,view,nullptr);
            vkDestroyImage(d,image,nullptr);
            vkFreeMemory(d,pixels,nullptr);
            vkDestroyShaderModule(d,shader,nullptr);
            vkDestroyShaderModule(d,vert,nullptr);
            vkDestroyShaderModule(d,frag,nullptr);
            vkDestroyPipelineCache(d,cache,nullptr);
#ifdef X5_PLUGIN_QUEUE
            vkDestroyPipelineLayout(d,dispatchLayout,nullptr);
#endif
            vkDestroyPipelineLayout(d,layout,nullptr);
            vkDestroyDescriptorPool(d,descriptors,nullptr);
            vkDestroyDescriptorSetLayout(d,desc,nullptr);
            if(ptr)vkUnmapMemory(d,mem);
            vkDestroyBuffer(d,buffer,nullptr);
            vkFreeMemory(d,mem,nullptr);
            vkDestroyDevice(d,nullptr);
        }
        if(inst)vkDestroyInstance(inst,nullptr);
    }
    uint32_t type(VkMemoryRequirements req,VkMemoryPropertyFlags flags){
        VkPhysicalDeviceMemoryProperties m{};
        vkGetPhysicalDeviceMemoryProperties(dev,&m);
        for(unsigned i=0;i<m.memoryTypeCount;i++)
            if((req.memoryTypeBits&(1u<<i)) && (m.memoryTypes[i].propertyFlags&flags)==flags)return i;
        throw std::runtime_error("memory type");
    }
    void init(bool indirect=false){
        VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        ai.pApplicationName="X5 reference";ai.apiVersion=VK_API_VERSION_1_3;
        VkInstanceCreateInfo ii{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};ii.pApplicationInfo=&ai;
        OK(vkCreateInstance(&ii,nullptr,&inst));
#ifdef X5_DIRECT
        bind_instance(inst);
#endif
        uint32_t n=0;OK(vkEnumeratePhysicalDevices(inst,&n,nullptr));require(n>0,"missing GPU");
        std::vector<VkPhysicalDevice> g(n);OK(vkEnumeratePhysicalDevices(inst,&n,g.data()));
        for(auto x:g){
            VkPhysicalDeviceProperties p{};vkGetPhysicalDeviceProperties(x,&p);
            if(p.vendorID==0x1002 && p.deviceID==0x1900 && p.apiVersion>=VK_API_VERSION_1_3){
                require(!dev,"multiple matching GPUs");dev=x;props=p;
            }
        }
        require(dev,"requires 1002:1900 and Vulkan 1.3");
        VkPhysicalDeviceSubgroupProperties groups{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES,&sub};
        VkPhysicalDeviceProperties2 pp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&groups};
        vkGetPhysicalDeviceProperties2(dev,&pp);
        require((groups.supportedStages&VK_SHADER_STAGE_COMPUTE_BIT) &&
            (groups.supportedOperations&VK_SUBGROUP_FEATURE_BASIC_BIT),"compute subgroup");
        VkPhysicalDeviceSubgroupSizeControlFeatures f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES};
        VkPhysicalDeviceDynamicRenderingFeatures render{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES,&f};
        VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,&render};
        vkGetPhysicalDeviceFeatures2(dev,&features);
        require(render.dynamicRendering,"dynamic rendering");
        control=f.subgroupSizeControl && f.computeFullSubgroups && (sub.requiredSubgroupSizeStages&VK_SHADER_STAGE_COMPUTE_BIT);
        vkGetPhysicalDeviceQueueFamilyProperties(dev,&n,nullptr);
        std::vector<VkQueueFamilyProperties> families(n);vkGetPhysicalDeviceQueueFamilyProperties(dev,&n,families.data());
        const unsigned need=VK_QUEUE_GRAPHICS_BIT|VK_QUEUE_COMPUTE_BIT;
        uint32_t q=0;while(q<n && (families[q].queueFlags&need)!=need)++q;
        require(q<n,"queue family");
        float priority=0.5f;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qi.queueFamilyIndex=q;qi.queueCount=1;qi.pQueuePriorities=&priority;
        VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};di.queueCreateInfoCount=1;
        di.pQueueCreateInfos=&qi;render.pNext=control?&f:nullptr;di.pNext=&render;
        uint32_t indices[]={q,q};
        VkDeviceQueueCreateInfo both[]={qi,qi};
        if(dedicated()){
            for(unsigned i=0;i<n;i++)if(families[i].queueCount &&
                (families[i].queueFlags&need)==VK_QUEUE_COMPUTE_BIT){indices[1]=i;break;}
            require(indices[1]!=q,"missing dedicated compute queue");
            both[1].queueFamilyIndex=indices[1];
            di.pQueueCreateInfos=both;di.queueCreateInfoCount=2;
        }
        VkPhysicalDeviceFeatures enabled{};
        if(translated){require(features.features.robustBufferAccess,"robust storage");enabled.robustBufferAccess=VK_TRUE;di.pEnabledFeatures=&enabled;}
        OK(vkCreateDevice(dev,&di,nullptr,&d));
#ifdef X5_DIRECT
        bind_device(d);
#endif
        vkGetDeviceQueue(d,q,0,&queue);
#ifdef X5_PLUGIN_QUEUE
        family=q;asyncFamily=indices[1];
        if(dedicated()){
            vkGetDeviceQueue(d,asyncFamily,0,&asyncQueue);
            require(asyncQueue && asyncQueue!=queue,"compute queue identity");
        }
#else
        VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pi.queueFamilyIndex=q;pi.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        OK(vkCreateCommandPool(d,&pi,nullptr,&pool));
        VkCommandBufferAllocateInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ci.commandPool=pool;ci.commandBufferCount=1;ci.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        OK(vkAllocateCommandBuffers(d,&ci,&cb));
        if(dedicated()){
            vkGetDeviceQueue(d,indices[1],0,&asyncQueue);
            require(asyncQueue && asyncQueue!=queue,"compute queue identity");
            pi.queueFamilyIndex=indices[1];
            OK(vkCreateCommandPool(d,&pi,nullptr,&asyncPool));
            ci.commandPool=asyncPool;
            OK(vkAllocateCommandBuffers(d,&ci,&asyncBuffer));
        }
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        OK(vkCreateFence(d,&fi,nullptr,&fence));
#endif
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size=total;bi.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        if(indirect)bi.usage|=VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
        if(dedicated()){
            bi.sharingMode=VK_SHARING_MODE_CONCURRENT;
            bi.queueFamilyIndexCount=2;bi.pQueueFamilyIndices=indices;
        }
        OK(vkCreateBuffer(d,&bi,nullptr,&buffer));
        VkMemoryRequirements req;vkGetBufferMemoryRequirements(d,buffer,&req);
        VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        mi.allocationSize=req.size;mi.memoryTypeIndex=type(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        OK(vkAllocateMemory(d,&mi,nullptr,&mem));OK(vkBindBufferMemory(d,buffer,mem,0));
        OK(vkMapMemory(d,mem,0,total,0,&ptr));
    }
    static constexpr VkFormat fmt=VK_FORMAT_B8G8R8A8_UNORM;
    void target(){
        VkFormatProperties fp{};vkGetPhysicalDeviceFormatProperties(dev,fmt,&fp);
        const unsigned required=VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT|VK_FORMAT_FEATURE_TRANSFER_SRC_BIT|VK_FORMAT_FEATURE_TRANSFER_DST_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        require((fp.optimalTilingFeatures&required)==required,"BGRA target");
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType=VK_IMAGE_TYPE_2D;ii.extent={width,height,1};ii.format=fmt;
        ii.mipLevels=1;ii.arrayLayers=1;ii.samples=VK_SAMPLE_COUNT_1_BIT;
        ii.tiling=VK_IMAGE_TILING_OPTIMAL;ii.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
        OK(vkCreateImage(d,&ii,nullptr,&image));
        VkMemoryRequirements req{};vkGetImageMemoryRequirements(d,image,&req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.memoryTypeIndex=type(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);ai.allocationSize=req.size;
        OK(vkAllocateMemory(d,&ai,nullptr,&pixels));OK(vkBindImageMemory(d,image,pixels,0));
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image=image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=fmt;
        vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        OK(vkCreateImageView(d,&vi,nullptr,&view));
    }
    void reload(){
        size_t n=0;OK(vkGetPipelineCacheData(d,cache,&n,nullptr));
        require(n>=32 && n<=32*1024*1024,"cache bounds");
        std::vector<uint8_t> data(n);OK(vkGetPipelineCacheData(d,cache,&n,data.data()));
        require(n>=32 && n<=data.size() && x5_word(data.data(),0)==32 &&
            x5_word(data.data(),1)==VK_PIPELINE_CACHE_HEADER_VERSION_ONE &&
            x5_word(data.data(),2)==props.vendorID && x5_word(data.data(),3)==props.deviceID &&
            !memcmp(data.data()+16,props.pipelineCacheUUID,VK_UUID_SIZE),"cache identity");
        VkPipelineCacheCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        ci.initialDataSize=n;ci.pInitialData=data.data();
        VkPipelineCache fresh{};OK(vkCreatePipelineCache(d,&ci,nullptr,&fresh));
        vkDestroyPipelineCache(d,cache,nullptr);cache=fresh;
    }
    void pipeline(){
        VkPipelineShaderStageCreateInfo stages[2]{};
        for(unsigned i=0;i<2;i++){
            stages[i].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[i].stage=i?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT;
            stages[i].module=i?frag:vert;stages[i].pName="main";
        }
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkViewport vp{0,0,float(width),float(height),0,1};VkRect2D sc{{0,0},{width,height}};
        VkPipelineViewportStateCreateInfo viewports{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewports.viewportCount=1;viewports.pViewports=&vp;viewports.scissorCount=1;viewports.pScissors=&sc;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode=VK_POLYGON_MODE_FILL;rs.lineWidth=1;rs.cullMode=VK_CULL_MODE_NONE;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState color{};color.colorWriteMask=15;
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blend.attachmentCount=1;blend.pAttachments=&color;
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rendering.colorAttachmentCount=1;rendering.pColorAttachmentFormats=&fmt;
        VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,&rendering};
        pi.stageCount=2;pi.pStages=stages;pi.pVertexInputState=&vi;pi.pInputAssemblyState=&ia;
        pi.pViewportState=&viewports;pi.pRasterizationState=&rs;pi.pMultisampleState=&ms;
        const VkDynamicState states[]={VK_DYNAMIC_STATE_SCISSOR,VK_DYNAMIC_STATE_VIEWPORT};
        VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
#ifdef X5_PLUGIN_QUEUE
        dynamic.dynamicStateCount=2;
#else
        dynamic.dynamicStateCount=1;
#endif
        dynamic.pDynamicStates=states;
        pi.pDynamicState=&dynamic;
        pi.pColorBlendState=&blend;pi.layout=layout;
        OK(vkCreateGraphicsPipelines(d,cache,1,&pi,nullptr,&pipe));
    }
    void offscreen(){
        target();
        for(unsigned i=0;i<32;i++){
            if(i==16)pipeline();
            if(i==24){
                vkDestroyPipeline(d,pipe,nullptr);pipe=VK_NULL_HANDLE;
                reload();pipeline();
            }
            begin();
#ifndef X5_MOCK
            x5_seed_upload(static_cast<uint8_t *>(ptr)+bytes,i);
#endif
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
            b.image=image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
            b.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;b.newLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            b.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                0,0,nullptr,0,nullptr,1,&b);
            VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            color.imageView=view;color.imageLayout=b.newLayout;color.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;
            color.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
            const bool red=i&1;
            color.clearValue.color.float32[red?0:2]=1; color.clearValue.color.float32[3]=1;
            VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
            ri.renderArea.extent={width,height};ri.layerCount=1;ri.colorAttachmentCount=1;ri.pColorAttachments=&color;
            vkCmdBeginRendering(cb,&ri);
            if(i>=16){
                X5Clip clip=x5_clip(i);
                const VkRect2D sc={{int32_t(clip.x),int32_t(clip.y)},{clip.w,clip.h}};
#ifdef X5_PLUGIN_QUEUE
                require(!x5_plugin_clip(cb,pipe,width,height,&sc),"plugin dynamic state");
#else
                vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe);
                vkCmdSetScissor(cb,0,1,&sc);
#endif
                if(!translated)vkCmdPushConstants(cb,layout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(i),&i);
#ifdef X5_PLUGIN_QUEUE
                require(!x5_plugin_draw(cb,translated?3*i:0),"plugin draw");
#else
                vkCmdDraw(cb,3,1,translated?3*i:0,0);
#endif
            }
            vkCmdEndRendering(cb);
#ifdef X5_PLUGIN_QUEUE
            require(!x5_plugin_read(cb,image,buffer,width,height,bytes,X5_OFFSET,X5_STRIDE),"plugin image readback");
#else
            b.oldLayout=b.newLayout;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            b.srcAccessMask=b.dstAccessMask;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
                0,0,nullptr,0,nullptr,1,&b);
            VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
            copy.bufferOffset=X5_OFFSET;copy.bufferRowLength=X5_STRIDE/4;copy.bufferImageHeight=height;
            copy.imageExtent={width,height,1};
            vkCmdCopyImageToBuffer(cb,image,b.newLayout,buffer,1,&copy);
#endif
            constexpr size_t from=bytes+X5_OFFSET,to=2*bytes+X5_OFFSET;
#ifdef X5_PLUGIN_QUEUE
            require(!x5_plugin_transfer(cb,image,buffer,width,height,total,from,to,X5_STRIDE),"plugin blit");
#else
            b.oldLayout=b.newLayout;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
                0,0,nullptr,0,nullptr,1,&b);
            copy.bufferOffset=from;
            vkCmdCopyBufferToImage(cb,buffer,image,b.newLayout,1,&copy);
            b.oldLayout=b.newLayout;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
                0,0,nullptr,0,nullptr,1,&b);
            copy.bufferOffset=to;
            vkCmdCopyImageToBuffer(cb,image,b.newLayout,buffer,1,&copy);
#endif
            finish(VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT);
#ifdef X5_MOCK
            unchanged();++recorded;continue;
#endif
            require(x5_frame(static_cast<const uint8_t*>(ptr),bytes,i),"clipped frame or guard mismatch");
            if(i>=16){auto clip=x5_clip(i);shaded+=clip.w*clip.h;}
            guards+=bytes-width*height*4;
            auto *source=static_cast<const uint8_t *>(ptr)+bytes;
            require(x5_roundtrip(source,source+bytes,bytes,i),"upload readback mismatch");
            returned+=width*height;
        }
    }
    void prepare(){
        VkDescriptorSetLayoutBinding binding{0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
        VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        li.bindingCount=1;li.pBindings=&binding;OK(vkCreateDescriptorSetLayout(d,&li,nullptr,&desc));
        VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1};
        VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpi.poolSizeCount=1;dpi.pPoolSizes=&size;dpi.maxSets=1;
#ifdef X5_PLUGIN_QUEUE
        dpi.maxSets=2;size.descriptorCount=2;
#endif
        OK(vkCreateDescriptorPool(d,&dpi,nullptr,&descriptors));
        VkDescriptorSetAllocateInfo si{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        si.descriptorPool=descriptors;si.descriptorSetCount=1;si.pSetLayouts=&desc;OK(vkAllocateDescriptorSets(d,&si,&set));
        VkDescriptorBufferInfo info{buffer,0,bytes};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet=set;write.descriptorCount=1;write.descriptorType=binding.descriptorType;write.pBufferInfo=&info;
        vkUpdateDescriptorSets(d,1,&write,0,nullptr);
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        VkPushConstantRange range{translated?VK_SHADER_STAGE_COMPUTE_BIT:VK_SHADER_STAGE_FRAGMENT_BIT,0,translated?64u:4u};
        pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&range;
        pl.setLayoutCount=1;pl.pSetLayouts=&desc;OK(vkCreatePipelineLayout(d,&pl,nullptr,&layout));
#ifdef X5_PLUGIN_QUEUE
        OK(vkAllocateDescriptorSets(d,&si,&second));
        write.dstSet=second;vkUpdateDescriptorSets(d,1,&write,0,nullptr);
        const VkDescriptorSetLayout pair[2]={desc,desc};
        range={VK_SHADER_STAGE_COMPUTE_BIT,0,64};
        pl.setLayoutCount=2;pl.pSetLayouts=pair;
        OK(vkCreatePipelineLayout(d,&pl,nullptr,&dispatchLayout));
#endif
        load("comp.spv",shader);load("vert.spv",vert);load("frag.spv",frag);
        VkPipelineCacheCreateInfo infoCache{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        OK(vkCreatePipelineCache(d,&infoCache,nullptr,&cache));
    }
    void load(const char *path,VkShaderModule &output){
#ifdef X5_DIRECT
        size_t len=0;
        const uint32_t *code=x5shaders::find(path,len);
        require(code && x5_spirv_cacheable(code,len),"embedded shader");
#else
        std::ifstream file(path,std::ios::binary|std::ios::ate);
        std::streamoff len=file.tellg();require(len>0 && len<=65536 && len%4==0,"shader length");
        std::vector<uint32_t> spv(len/4);file.seekg(0);file.read(reinterpret_cast<char*>(spv.data()),len);
        require(file.good() && x5_spirv_cacheable(spv.data(),len),"SPIR-V input");
        const uint32_t *code=spv.data();
#endif
        VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};sm.pCode=code;sm.codeSize=len;
        OK(vkCreateShaderModule(d,&sm,nullptr,&output));
    }
#ifdef X5_MOCK
    unsigned recorded=0;
    void unchanged() const {
        const auto *p=static_cast<const volatile uint8_t*>(ptr);
        for(unsigned i=0;i<total;i++)require(p[i]==0xa5,"mock modified GPU target");
    }
#endif
    void begin(){
        memset(ptr,0xa5,total);
#ifdef X5_PLUGIN_QUEUE
        require(!x5_plugin_begin(d,queue,family,&cb,vkGetDeviceProcAddr),"plugin allocate");
#else
        OK(vkResetFences(d,1,&fence));OK(vkResetCommandBuffer(cb,0));
        VkCommandBufferBeginInfo start{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        OK(vkBeginCommandBuffer(cb,&start));
#endif
    }
    void finish(VkPipelineStageFlags src,VkAccessFlags access){
        VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};mb.srcAccessMask=access;mb.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cb,src,VK_PIPELINE_STAGE_HOST_BIT,0,1,&mb,0,nullptr,0,nullptr);
#ifdef X5_PLUGIN_QUEUE
        require(!x5_plugin_submit(queue,cb),"plugin queue");
        cb=nullptr;
#else
        OK(vkEndCommandBuffer(cb));VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount=1;submit.pCommandBuffers=&cb;
#if defined(X5_DIRECT) && defined(__APPLE__)
        before(d);
#endif
        OK(vkQueueSubmit(queue,1,&submit,fence));OK(vkWaitForFences(d,1,&fence,VK_TRUE,3000000000ull));
#endif
#if defined(X5_DIRECT) && defined(__APPLE__)
        after(d,(dedicated() && src==VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT)?1:2);
#endif
    }
    unsigned compute(unsigned wave){
        const uint32_t local[]={128,1,1};
        if(wave && (!control || wave<sub.minSubgroupSize || wave>sub.maxSubgroupSize ||
            !x5_wave_fit({wave,sub.maxComputeWorkgroupSubgroups,props.limits.maxComputeWorkGroupInvocations,1},local,0)))return 0;
        VkPipelineShaderStageRequiredSubgroupSizeCreateInfo size{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_REQUIRED_SUBGROUP_SIZE_CREATE_INFO,nullptr,wave};
        VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        ci.layout=layout;ci.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=shader;ci.stage.pName="main";
        if(wave){ci.stage.pNext=&size;ci.stage.flags=VK_PIPELINE_SHADER_STAGE_CREATE_REQUIRE_FULL_SUBGROUPS_BIT;}
        // LocalSize.X and WorkgroupSize.X from the checked metal2vulkan layout.
        const VkSpecializationMapEntry entries[]={{0,0,4},{5,0,4}};
        const uint32_t sizeX=128;
        const VkSpecializationInfo spec{2,entries,4,&sizeX};
        if(translated)ci.stage.pSpecializationInfo=&spec;
#ifdef X5_PLUGIN_QUEUE
        ci.layout=dispatchLayout;
#endif
        OK(vkCreateComputePipelines(d,cache,1,&ci,nullptr,&pipe));
#ifdef X5_PLUGIN_QUEUE
        begin();
        require(!x5_plugin_dispatch(cb,pipe,dispatchLayout,set,second,&props.limits,words,translated),"plugin compute");
#else
        begin();vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pipe);
        vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
        // One dispatch region, zero base group, no buffer offset or deep threadgroup.
        const uint32_t region[16]={0,0,0,127,words,1,1};
        if(translated)vkCmdPushConstants(cb,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof region,region);
        vkCmdDispatch(cb,words/128,1,1);
#endif
        finish(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT);
#ifdef X5_MOCK
        unchanged();++recorded;
        vkDestroyPipeline(d,pipe,nullptr);pipe=VK_NULL_HANDLE;
        return wave;
#endif
        auto *padding=static_cast<const uint8_t*>(ptr);
        for(unsigned i=words*8;i<total;i++)require(padding[i]==0xa5,"compute guard modified");
        auto *data=static_cast<const uint32_t*>(ptr);unsigned reported=data[1];
        if(translated)require(reported==32,"Metal SIMD width");
        else require((reported==32 || reported==64) && (!wave || reported==wave),"subgroup size");
        for(unsigned i=0;i<words;i++)require(data[i*2]==((i*1664525u+1013904223u)^(i>>3)) &&
            data[i*2+1]==reported,"compute mismatch");
        vkDestroyPipeline(d,pipe,nullptr);pipe=VK_NULL_HANDLE;
        return reported;
    }
};
#ifdef X5_EDGES
#if defined(__APPLE__) && defined(X5_DIRECT)
#define X5_EDGE_PROOF
#endif
#include "native/EdgeTrial.hpp"
#ifdef X5_RELAY
#include "native/RelayTrial.hpp"
#endif
#endif
#ifndef X5_TRIAL_LIBRARY
#ifdef X5_MOCK
int wmain(int argc,wchar_t **argv){
#elif defined(X5_DIRECT)
int main(int argc,char **argv){
#else
int main(){
#endif
    try{
#if defined(X5_EDGES) && defined(X5_DIRECT) && defined(__APPLE__)
#ifdef X5_RELAY
        if(argc==2 && (!strcmp(argv[1],"--graphics-first") || !strcmp(argv[1],"--compute-first"))){
            const bool compute=!strcmp(argv[1],"--compute-first");
            RelayTrial e;e.open(argc,argv);e.setup();e.link();
            for(unsigned i=0;i<X5_EDGE_N;++i)e.relay(i,compute);
            require(e.proof.count==X5_EDGE_N && e.produced==X5_EDGE_N && e.verified==X5_EDGE_N &&
                    e.made==24 && e.commands==24,"incomplete native relay");
            std::printf("{\"backend\":\"Darwin RADV\",\"edge_grids\":%u,\"indirect\":%u,\"positions\":9641,"
                        "\"checked_bytes\":%u,\"grid_sha256\":[%s],\"service\":%llu,\"parent\":%llu,\"cu\":%llu,\"rb\":%llu,"
                        "\"epoch\":%llu,\"producer\":\"%s\",\"producer_records\":48,\"start\":%llu,\"submitted\":%llu,\"retired\":%llu,"
                        "\"graphics\":%llu,\"compute\":%llu}\n",
                        e.verified,e.commands,e.total*X5_EDGE_N,e.proof.items,e.snapshot.pin[X5_B_SERVICE],e.snapshot.pin[X5_B_PARENT],
                        e.snapshot.pin[X5_B_CU],e.snapshot.pin[X5_B_RB],e.previous[X5_P_EPOCH],
                        compute?"compute":"graphics",e.first[X5_P_SUBMIT],e.previous[X5_P_SUBMIT],e.previous[X5_P_RETIRED],
                        e.previous[X5_P_GFX]-e.first[X5_P_GFX],e.previous[X5_P_COMPUTE]-e.first[X5_P_COMPUTE]);
            return 0;
        }
#endif
        if(argc==2 && (!strcmp(argv[1],"--edges-graphics") || !strcmp(argv[1],"--edges-compute"))){
            EdgeTrial e;e.open(argc,argv);e.start();
            for(unsigned i=0;i<X5_EDGE_N;++i)e.grid(i);
            require(e.proof.count==X5_EDGE_N && e.verified==X5_EDGE_N && e.made==24 && e.commands==24,"incomplete native edges");
            std::printf("{\"backend\":\"Darwin RADV\",\"edge_grids\":%u,\"dispatches\":%u,\"positions\":9641,"
                        "\"checked_bytes\":%u,\"grid_sha256\":[%s],\"service\":%llu,\"parent\":%llu,\"cu\":%llu,\"rb\":%llu,"
                        "\"epoch\":%llu,\"dedicated\":%s,\"start\":%llu,\"submitted\":%llu,\"retired\":%llu,"
                        "\"graphics\":%llu,\"compute\":%llu}\n",
                        e.verified,e.commands,e.total*X5_EDGE_N,e.proof.items,e.snapshot.pin[X5_B_SERVICE],e.snapshot.pin[X5_B_PARENT],
                        e.snapshot.pin[X5_B_CU],e.snapshot.pin[X5_B_RB],e.previous[X5_P_EPOCH],
                        e.dedicated()?"true":"false",e.first[X5_P_SUBMIT],e.previous[X5_P_SUBMIT],e.previous[X5_P_RETIRED],
                        e.previous[X5_P_GFX]-e.first[X5_P_GFX],e.previous[X5_P_COMPUTE]-e.first[X5_P_COMPUTE]);
            return 0;
        }
#endif
        Trial t;
#ifdef X5_DIRECT
        t.open(argc,argv);
#endif
        t.init();t.prepare();
        t.switchEngine();
        unsigned a=t.compute(0),b=t.compute(32),c=t.compute(64);
        t.switchEngine();
        if(t.dedicated())std::fprintf(stderr,"Dedicated compute dispatches verified by fence\n");
        t.offscreen();
#ifdef X5_PLUGIN_QUEUE
        require(!x5_plugin_close(),"plugin command pools");
#endif
#ifdef X5_MOCK
        require(t.recorded==35 && b==32 && c==64,"record count");
        std::printf("{\"hardware\":false,\"submissions\":35,\"dispatches\":3,\"clears\":16,\"draws\":16,\"untouched\":true}\n");
        return 0;
#endif
        require(t.shaded==240687 && t.guards==1196032 && t.returned==1179648,"insufficient raster coverage");
#if defined(X5_DIRECT) && defined(__APPLE__)
        require(t.verified==35 && a==32 && b==32 && c==32,"incomplete native render");
        std::printf("{\"backend\":\"Darwin RADV\",\"submissions\":%u,\"service\":%llu,\"parent\":%llu,\"cu\":%llu,\"rb\":%llu,\"epoch\":%llu,\"dedicated\":%s,"
                    "\"start\":%llu,\"submitted\":%llu,\"retired\":%llu,\"graphics\":%llu,\"compute\":%llu,"
                    "\"draw_pixels\":%u,\"clear_pixels\":%u,\"compute_records\":%u,\"cache_imports\":1,\"raster_pixels\":%u,\"guard_bytes\":%u,\"roundtrip_pixels\":%u}\n",
                    t.verified,t.snapshot.pin[X5_B_SERVICE],t.snapshot.pin[X5_B_PARENT],t.snapshot.pin[X5_B_CU],t.snapshot.pin[X5_B_RB],
           t.previous[X5_P_EPOCH],t.dedicated()?"true":"false",t.first[X5_P_SUBMIT],
                    t.previous[X5_P_SUBMIT],t.previous[X5_P_RETIRED],t.previous[X5_P_GFX]-t.first[X5_P_GFX],
                    t.previous[X5_P_COMPUTE]-t.first[X5_P_COMPUTE],t.width*t.height*16,t.width*t.height*16,t.words*3,t.shaded,t.guards,t.returned);
        return 0;
#endif
        if(Trial::translated){
            std::printf("{\"cache_imports\":1,\"draw_pixels\":%u,\"clear_pixels\":%u,\"raster_pixels\":%u,\"guard_bytes\":%u,\"roundtrip_pixels\":%u,\"words\":%u,\"metal_simd\":%u,\"requested32_passed\":%s,\"requested64_passed\":%s}\n",t.width*t.height*16,t.width*t.height*16,t.shaded,t.guards,t.returned,t.words,a,b?"true":"false",c?"true":"false");
            return 0;
        }
        std::printf("{\"cache_imports\":1,\"draw_pixels\":%u,\"clear_pixels\":%u,\"words\":%u,\"auto\":%u,\"wave32\":%u,\"wave64\":%u}\n",t.width*t.height*16,t.width*t.height*16,t.words,a,b,c);
    }catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
#endif
