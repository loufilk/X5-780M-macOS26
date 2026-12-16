// SPDX-License-Identifier: MIT
#define VK_NO_PROTOTYPES 1
#include <vulkan/vulkan.h>
#ifdef __APPLE__
#include "Provider.hpp"
#else
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "MetalCalls.hpp"
#if defined(X5_TRANSFER_MODEL) && !defined(X5_TRANSFER_INSPECT)
#error The model requires mapped views
#endif
#ifdef X5_TRANSFER_INSPECT
#if defined(X5_REFERENCE) || defined(__APPLE__)
#error Only for the in-process mock
#endif
extern "C" void x5_bind_target(void *);
#endif
#define OK(e) do{VkResult err=e; if(err){fprintf(stderr,"failed %s %d\n",#e,err);return 2;}}while(0)
#define GET(x) auto x=(PFN_##x)proc(instance,#x); if(!x){fprintf(stderr,"missing %s\n",#x);return 1;}
#if defined(__APPLE__) || defined(X5_REFERENCE)
#include "Volume.hpp"
#endif
#ifdef __APPLE__
int main(int n,char**args){
   if(n!=2)return 5;
   const bool soak=!strcmp(args[1],"--dual-soak");
   const bool dual=soak || !strcmp(args[1],"--dual-queue");
   const bool volume=!strcmp(args[1],"--native-volume");
   if(!dual && !volume && strcmp(args[1],"--native-submit"))return 5;
   x5probe::Provider image{};
   if(!image.load())return 4;
   auto proc=(PFN_vkGetInstanceProcAddr)image.symbol("vk_icdGetInstanceProcAddr");
   x5probe::Session snapshot{};
   if(!snapshot.load(image))return 4;
   uint64_t before[X5_PROGRESS_LEN]{},after[X5_PROGRESS_LEN]{};
#else
int wmain(int n,wchar_t**args){
   SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
#ifdef X5_REFERENCE
   if(n!=2)return 5;
   const bool soak=!wcscmp(args[1],L"--soak-reference");
   const bool dual=soak || !wcscmp(args[1],L"--dual-reference");
   const bool volume=!wcscmp(args[1],L"--volume-reference");
   if(!dual && !volume && wcscmp(args[1],L"--reference"))return 5;
   HMODULE m=LoadLibraryExW(L"vulkan-1.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
   if(!m)return 4;
   auto proc=(PFN_vkGetInstanceProcAddr)GetProcAddress(m,"vkGetInstanceProcAddr");
#else
   if(n!=3 || !AddDllDirectory(args[2]))return 5;
   const bool soak=getenv("X5_TEST_SOAK")!=nullptr;
   const bool dual=soak || getenv("X5_TEST_DUAL")!=nullptr;
   const char *fixture=getenv("RADV_DARWIN_MOCK");
   if(!fixture || strcmp(fixture,"1"))return 5;
   HMODULE m=LoadLibraryExW(args[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
   if(!m){fprintf(stderr,"Load %ld\n",GetLastError());return 4;}
   auto proc=(PFN_vkGetInstanceProcAddr)GetProcAddress(m,"vk_icdGetInstanceProcAddr");
#endif
#endif
   if(!proc)return 1;
   VkInstance instance=nullptr;
   GET(vkCreateInstance);
   VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
   app.pApplicationName="X5 offscreen";app.apiVersion=VK_API_VERSION_1_3;
   VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
   ci.pApplicationInfo=&app;
   OK(vkCreateInstance(&ci,nullptr,&instance));fprintf(stderr,"Instance created\n");
   GET(vkEnumeratePhysicalDevices);
   GET(vkGetPhysicalDeviceProperties);
   GET(vkGetPhysicalDeviceQueueFamilyProperties);
   GET(vkCreateDevice);
   GET(vkGetDeviceProcAddr);
   GET(vkDestroyInstance);
   uint32_t count=0;
   OK(vkEnumeratePhysicalDevices(instance,&count,nullptr));fprintf(stderr,"Devices %u\n",count);
   if(!count || count>32){vkDestroyInstance(instance,nullptr);return 3;}
   VkPhysicalDevice all[32]={},p=nullptr;
   OK(vkEnumeratePhysicalDevices(instance,&count,all));
   for(unsigned i=0;i<count;i++){
      VkPhysicalDeviceProperties info{};vkGetPhysicalDeviceProperties(all[i],&info);
      if(info.vendorID==0x1002 && info.deviceID==0x1900 && info.apiVersion>=VK_API_VERSION_1_3){
         if(p)return 5;
         p=all[i];
      }
   }
   if(!p)return 5;
#ifdef X5_REFERENCE
   GET(vkGetPhysicalDeviceProperties2);
   VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
   VkPhysicalDeviceProperties2 props2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
   props2.pNext=&driver;
   vkGetPhysicalDeviceProperties2(p,&props2);
   fprintf(stderr,"Windows reference driver %u\n",unsigned(driver.driverID));
   if(driver.driverID!=VK_DRIVER_ID_AMD_PROPRIETARY)return 5;
#endif
   VkPhysicalDeviceProperties props;vkGetPhysicalDeviceProperties(p,&props);
   fprintf(stderr,"GPU %s %x:%x\n",props.deviceName,props.vendorID,props.deviceID);
   if(props.vendorID!=0x1002 || props.deviceID!=0x1900 || props.apiVersion<VK_API_VERSION_1_3)return 5;
   VkQueueFamilyProperties qs[16];count=16;vkGetPhysicalDeviceQueueFamilyProperties(p,&count,qs);
#ifndef X5_REFERENCE
   unsigned graphics=0,compute=0;
   for(unsigned i=0;i<count;i++){
      if(qs[i].queueFlags&VK_QUEUE_GRAPHICS_BIT)graphics+=qs[i].queueCount;
      else if(qs[i].queueFlags&VK_QUEUE_COMPUTE_BIT)compute+=qs[i].queueCount;
   }
   if(graphics!=1 || compute!=1)return 12;
   fprintf(stderr,"One graphics and one compute ring\n");
#endif
   unsigned q=0;while(q<count&&!(qs[q].queueFlags&VK_QUEUE_GRAPHICS_BIT))q++;if(q>=count)return 5;
   float priority=0.25f;
   VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};qi.queueFamilyIndex=q;qi.queueCount=1;qi.pQueuePriorities=&priority;
   VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};di.queueCreateInfoCount=1;di.pQueueCreateInfos=&qi;
   uint32_t secondFamily=q;
   if(dual)for(unsigned i=0;i<count;++i)
      if((qs[i].queueFlags&(VK_QUEUE_GRAPHICS_BIT|VK_QUEUE_COMPUTE_BIT))==VK_QUEUE_COMPUTE_BIT){secondFamily=i;break;}
   if(dual && secondFamily==q)return 12;
   VkDeviceQueueCreateInfo pair[]={qi,qi};
   pair[1].queueFamilyIndex=secondFamily;
   di.queueCreateInfoCount=dual?2:1;di.pQueueCreateInfos=pair;
   GET(vkGetPhysicalDeviceFeatures2);
   VkPhysicalDeviceTimelineSemaphoreFeatures timeline{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES};
   VkPhysicalDeviceSynchronization2Features sync2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES};
   timeline.pNext=&sync2;
   VkPhysicalDeviceFeatures2 supported{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
   supported.pNext=&timeline;
   vkGetPhysicalDeviceFeatures2(p,&supported);
   if(!timeline.timelineSemaphore || !sync2.synchronization2)return 5;
   di.pNext=&timeline;
#if defined(__APPLE__) || defined(X5_REFERENCE)
   VkPhysicalDeviceFeatures imageFeatures{};
   if(volume){
      if(!supported.features.textureCompressionBC)return 5;
      imageFeatures.textureCompressionBC=VK_TRUE;
      di.pEnabledFeatures=&imageFeatures;
   }
#endif
   VkDevice d{};
   const VkResult created=vkCreateDevice(p,&di,nullptr,&d);
   if(created!=VK_SUCCESS) {
      fprintf(stderr,"CreateDevice returned %d\n",int(created));
      vkDestroyInstance(instance,nullptr);
      return 2;
   }
   fprintf(stderr,"Device OK\n");
#define DEV(x) auto x=(PFN_##x)vkGetDeviceProcAddr(d,#x); if(!x){fprintf(stderr,"missing %s\n",#x);return 1;}
   if(!x5_bindings(instance,d,proc,vkGetDeviceProcAddr))return 11;
   fprintf(stderr,"Resolved 108 required Metal entries\n");
   DEV(vkGetDeviceQueue);DEV(vkCreateFence);DEV(vkDestroyFence);DEV(vkWaitForFences);DEV(vkQueueSubmit);DEV(vkDestroyDevice);
   DEV(vkCreateCommandPool);DEV(vkDestroyCommandPool);DEV(vkAllocateCommandBuffers);DEV(vkBeginCommandBuffer);DEV(vkEndCommandBuffer);
   VkQueue queue=nullptr;vkGetDeviceQueue(d,q,0,&queue);if(!queue)return 1;
#if defined(__APPLE__) || defined(X5_REFERENCE)
   if(volume){
      GET(vkGetPhysicalDeviceMemoryProperties);
      VkPhysicalDeviceMemoryProperties types{};
      vkGetPhysicalDeviceMemoryProperties(p,&types);
      x5volume::Counts counts{};
#ifdef __APPLE__
      if(snapshot(d,before,X5_PROGRESS_LEN) || !x5_progress_valid(before))return 9;
      uint64_t previous[X5_PROGRESS_LEN];memcpy(previous,before,sizeof before);
#endif
      for(unsigned i=0;i<X5_PLANE_COUNT;++i){
         if(auto rc=x5volume::run(p,d,queue,q,vkGetDeviceProcAddr,types,i,counts))return rc;
#ifdef __APPLE__
         if(snapshot(d,after,X5_PROGRESS_LEN) || !x5_progress_proves(previous,after,2) ||
            after[X5_P_COMPUTE]!=previous[X5_P_COMPUTE])return 9;
         memcpy(previous,after,sizeof after);
#endif
      }
      if(counts.payload!=4437 || counts.preserved!=61099)return 7;
#ifdef X5_PLANE_PLUGIN
      if(x5_plugin_planes_close())return 11;
#endif
      vkDestroyDevice(d,nullptr);vkDestroyInstance(instance,nullptr);
#ifdef __APPLE__
      printf("{\"backend\":\"Darwin RADV\",\"service\":%llu,\"parent\":%llu,\"cu\":%llu,\"rb\":%llu,"
             "\"epoch\":%llu,\"start\":%llu,\"submitted\":%llu,\"retired\":%llu,"
             "\"graphics\":%llu,\"compute\":0,\"planes\":4,\"payload\":%u,\"preserved\":%u}\n",
             snapshot.pin[X5_B_SERVICE],snapshot.pin[X5_B_PARENT],snapshot.pin[X5_B_CU],snapshot.pin[X5_B_RB],
             after[X5_P_EPOCH],before[X5_P_SUBMIT],after[X5_P_SUBMIT],after[X5_P_RETIRED],
             after[X5_P_GFX]-before[X5_P_GFX],counts.payload,counts.preserved);
#else
      FreeLibrary(m);
      fprintf(stderr,"Windows hardware. Four image cases, %u payload bytes, %u unchanged bytes.\n",
              counts.payload,counts.preserved);
#endif
      return 0;
   }
#endif
   VkQueue queue2=nullptr;vkGetDeviceQueue(d,secondFamily,0,&queue2);if(!queue2 || (dual && queue==queue2))return 12;
   DEV(vkQueueSubmit2);DEV(vkCreateSemaphore);DEV(vkDestroySemaphore);
   DEV(vkWaitSemaphores);DEV(vkGetSemaphoreCounterValue);
   VkSemaphoreTypeCreateInfo kind{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
   kind.semaphoreType=VK_SEMAPHORE_TYPE_TIMELINE;
   VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
   sci.pNext=&kind;
   VkSemaphore sem{};
   OK(vkCreateSemaphore(d,&sci,nullptr,&sem));
   GET(vkGetPhysicalDeviceMemoryProperties);
   DEV(vkCreateBuffer);DEV(vkGetBufferMemoryRequirements);DEV(vkAllocateMemory);DEV(vkBindBufferMemory);
   DEV(vkMapMemory);DEV(vkFlushMappedMemoryRanges);DEV(vkInvalidateMappedMemoryRanges);DEV(vkUnmapMemory);
   DEV(vkDestroyBuffer);DEV(vkFreeMemory);
   DEV(vkCmdCopyBuffer);DEV(vkCmdFillBuffer);DEV(vkCmdPipelineBarrier);
   constexpr uint32_t words=4096, poison=0x2a581f36u, fill=0xf4316729u;
   constexpr VkDeviceSize span=words*sizeof(uint32_t);
   VkBufferCreateInfo bufInfo{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
   bufInfo.size=4*span;bufInfo.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
   uint32_t families[]={q,secondFamily};
   if(dual){
      bufInfo.sharingMode=VK_SHARING_MODE_CONCURRENT;
      bufInfo.queueFamilyIndexCount=2;bufInfo.pQueueFamilyIndices=families;
   }
   VkBuffer buffer{};OK(vkCreateBuffer(d,&bufInfo,nullptr,&buffer));
   VkMemoryRequirements req{};vkGetBufferMemoryRequirements(d,buffer,&req);
   VkPhysicalDeviceMemoryProperties ram{};vkGetPhysicalDeviceMemoryProperties(p,&ram);
   uint32_t type=0;
   for(;type<ram.memoryTypeCount;type++)
      if((req.memoryTypeBits&(1u<<type)) && (ram.memoryTypes[type].propertyFlags&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT))
         break;
   if(type==ram.memoryTypeCount || req.size>16*1024*1024 || req.size<bufInfo.size)return 6;
   VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
   alloc.allocationSize=req.size;alloc.memoryTypeIndex=type;
   VkDeviceMemory mem{};OK(vkAllocateMemory(d,&alloc,nullptr,&mem));
   OK(vkBindBufferMemory(d,buffer,mem,0));
   void *raw=nullptr;OK(vkMapMemory(d,mem,0,VK_WHOLE_SIZE,0,&raw));
   if(!raw)return 6;
   auto *data=static_cast<volatile uint32_t*>(raw);
   VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
   range.memory=mem;range.size=VK_WHOLE_SIZE;
   DEV(vkResetFences);
   VkFence fence{};VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};OK(vkCreateFence(d,&fi,nullptr,&fence));
   VkCommandPool pool{};
   VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pi.queueFamilyIndex=q;OK(vkCreateCommandPool(d,&pi,nullptr,&pool));
   VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};ai.commandPool=pool;ai.commandBufferCount=1;
   VkCommandBuffer cb{};OK(vkAllocateCommandBuffers(d,&ai,&cb));
   VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};OK(vkBeginCommandBuffer(cb,&bi));
   VkBufferCopy copy{0,span,span};
   vkCmdCopyBuffer(cb,buffer,buffer,1,&copy);
   vkCmdFillBuffer(cb,buffer,span*2,span,fill);
   VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
   barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
   vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                        0,1,&barrier,0,nullptr,0,nullptr);
   OK(vkEndCommandBuffer(cb));
   VkCommandPool pool2{};
   pi.queueFamilyIndex=secondFamily;
   OK(vkCreateCommandPool(d,&pi,nullptr,&pool2));
   if(dual)fprintf(stderr,"Dedicated compute consumer\n");
   ai.commandPool=pool2;
   VkCommandBuffer cb2{};OK(vkAllocateCommandBuffers(d,&ai,&cb2));
   OK(vkBeginCommandBuffer(cb2,&bi));
   VkBufferCopy second{span*2,span*3,span};
   vkCmdCopyBuffer(cb2,buffer,buffer,1,&second);
   vkCmdPipelineBarrier(cb2,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                        0,1,&barrier,0,nullptr,0,nullptr);
   OK(vkEndCommandBuffer(cb2));
   const unsigned rounds=soak?129:1;
   bool untouched=true,executed=true,sourceOK=true;
#ifdef X5_TRANSFER_INSPECT
   x5_bind_target(raw);
#endif
   for(unsigned round=0;round<rounds;round++){
      if(round)OK(vkResetFences(d,1,&fence));
      auto value=[round](uint32_t i){return (0xa739ce81u*i)^0x36f7c85au^(round*0x53ac0ff1u);};
      for(uint32_t i=0;i<4*words;i++)data[i]=i<words?value(i):poison;
      OK(vkFlushMappedMemoryRanges(d,1,&range));
      VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=1;si.pCommandBuffers=&cb;
#ifdef __APPLE__
      uint64_t current[X5_PROGRESS_LEN]={};
      if(snapshot(d,current,X5_PROGRESS_LEN) || !x5_progress_valid(current))return 8;
      if(!round)memcpy(before,current,sizeof before);
      if(round && !x5_progress_follows(after,current))return 9;
#endif
      const uint64_t firstValue=1+round*2,lastValue=firstValue+1;
      VkTimelineSemaphoreSubmitInfo ts{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
      ts.signalSemaphoreValueCount=1;ts.pSignalSemaphoreValues=&firstValue;
      si.pNext=&ts;si.signalSemaphoreCount=1;si.pSignalSemaphores=&sem;
      OK(vkQueueSubmit(queue,1,&si,VK_NULL_HANDLE));
      VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
      wait.semaphore=sem;wait.value=firstValue;wait.stageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
      auto signal=wait;signal.value=lastValue;
      VkCommandBufferSubmitInfo packet{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
      packet.commandBuffer=cb2;packet.deviceMask=1;
      VkSubmitInfo2 next{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
      next.waitSemaphoreInfoCount=1;next.pWaitSemaphoreInfos=&wait;
      next.commandBufferInfoCount=1;next.pCommandBufferInfos=&packet;
      next.signalSemaphoreInfoCount=1;next.pSignalSemaphoreInfos=&signal;
      OK(vkQueueSubmit2(queue2,1,&next,fence));if(!round)fprintf(stderr,"Submit OK\n");
      OK(vkWaitForFences(d,1,&fence,1,2000000000));if(!round)fprintf(stderr,"Fence OK\n");
#ifdef __APPLE__
      if(snapshot(d,after,X5_PROGRESS_LEN) || !x5_progress_proves(current,after,dual?3:2))return 9;
      if(!dual && (after[X5_P_GFX]-current[X5_P_GFX]<2 || after[X5_P_COMPUTE]!=current[X5_P_COMPUTE]))return 9;
#endif
      VkSemaphoreWaitInfo tw{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
      tw.semaphoreCount=1;tw.pSemaphores=&sem;tw.pValues=&lastValue;
      OK(vkWaitSemaphores(d,&tw,2000000000));
      uint64_t completed=0;
      OK(vkGetSemaphoreCounterValue(d,sem,&completed));
      if(completed!=lastValue)return 10;
      if(!round)fprintf(stderr,"Timeline 2 confirmed\n");
      OK(vkInvalidateMappedMemoryRanges(d,1,&range));
      for(uint32_t i=0;i<words;i++){
         sourceOK &= data[i]==value(i);
         untouched &= data[i+words]==poison && data[i+words*2]==poison && data[i+words*3]==poison;
         executed &= data[i+words]==value(i) && data[i+words*2]==fill && data[i+words*3]==fill;
      }
   }
   fprintf(stderr,"Queue rounds %u timeline %u words %u\n",rounds,rounds*2,rounds*4*words);
   vkDestroySemaphore(d,sem,nullptr);
#ifdef X5_TRANSFER_INSPECT
   x5_bind_target(nullptr);
#endif
   vkUnmapMemory(d,mem);
   vkDestroyBuffer(d,buffer,nullptr);
   vkFreeMemory(d,mem,nullptr);
   vkDestroyFence(d,fence,nullptr);vkDestroyCommandPool(d,pool,nullptr);vkDestroyCommandPool(d,pool2,nullptr);vkDestroyDevice(d,nullptr);vkDestroyInstance(instance,nullptr);
#ifndef __APPLE__
   FreeLibrary(m);
#endif
#ifdef __APPLE__
   if(!sourceOK || !executed || untouched)return 7;
   printf("{\"backend\":\"Darwin RADV\",\"service\":%llu,\"parent\":%llu,\"cu\":%llu,\"rb\":%llu,\"epoch\":%llu,\"start\":%llu,\"submitted\":%llu,"
          "\"retired\":%llu,\"graphics\":%llu,\"compute\":%llu,\"words\":%u}\n",snapshot.pin[X5_B_SERVICE],snapshot.pin[X5_B_PARENT],snapshot.pin[X5_B_CU],snapshot.pin[X5_B_RB],
           after[X5_P_EPOCH],before[X5_P_SUBMIT],
          after[X5_P_SUBMIT],after[X5_P_RETIRED],after[X5_P_GFX]-before[X5_P_GFX],after[X5_P_COMPUTE]-before[X5_P_COMPUTE],rounds*4*words);
#elif defined(X5_TRANSFER_MODEL)
   if(!sourceOK || !executed || untouched)return 7;
   fprintf(stderr,"CPU model only. Readback %u words. hardware=false\n",rounds*4*words);
#elif defined(X5_REFERENCE)
   if(!sourceOK || !executed || untouched)return 7;
   fprintf(stderr,"Windows hardware. Source, copy and fill verified %u words.\n",rounds*4*words);
#else
   if(!sourceOK || executed || !untouched)return 7;
   fprintf(stderr,"Mock only. Three target regions remained untouched.\n");
#endif
   return 0;
}
