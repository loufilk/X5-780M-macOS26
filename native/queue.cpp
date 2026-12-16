// SPDX-License-Identifier: MIT
#define VK_NO_PROTOTYPES 1
#include <vulkan/vulkan.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define OK(e) do{VkResult err=e; if(err){fprintf(stderr,"failed %s %d\n",#e,err);return 2;}}while(0)
#define GET(x) auto x=(PFN_##x)proc(instance,#x); if(!x){fprintf(stderr,"missing %s\n",#x);return 1;}
int wmain(int n,wchar_t**args){
   SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
   if(n!=3 || !AddDllDirectory(args[2]))return 5;
   const char *fixture=getenv("RADV_DARWIN_MOCK");
   if(!fixture || strcmp(fixture,"1"))return 5;
   HMODULE m=LoadLibraryExW(args[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
   if(!m){fprintf(stderr,"Load %ld\n",GetLastError());return 4;}
   auto proc=(PFN_vkGetInstanceProcAddr)GetProcAddress(m,"vk_icdGetInstanceProcAddr");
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
   if(count!=1){vkDestroyInstance(instance,nullptr);return 3;}
   VkPhysicalDevice p;
   OK(vkEnumeratePhysicalDevices(instance,&count,&p));
   VkPhysicalDeviceProperties props;vkGetPhysicalDeviceProperties(p,&props);
   fprintf(stderr,"GPU %s %x:%x\n",props.deviceName,props.vendorID,props.deviceID);
   if(props.vendorID!=0x1002 || props.deviceID!=0x1900 || props.apiVersion<VK_API_VERSION_1_3)return 5;
   VkQueueFamilyProperties qs[16];count=16;vkGetPhysicalDeviceQueueFamilyProperties(p,&count,qs);
   unsigned q=0;while(q<count&&!(qs[q].queueFlags&VK_QUEUE_GRAPHICS_BIT))q++;if(q>=count)return 5;
   float priority=0.25f;
   VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};qi.queueFamilyIndex=q;qi.queueCount=1;qi.pQueuePriorities=&priority;
   VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};di.queueCreateInfoCount=1;di.pQueueCreateInfos=&qi;
   VkDevice d{};
   const VkResult created=vkCreateDevice(p,&di,nullptr,&d);
   if(created!=VK_SUCCESS) {
      fprintf(stderr,"CreateDevice returned %d\\n",int(created));
      vkDestroyInstance(instance,nullptr);
      return 2;
   }
   fprintf(stderr,"Device OK\\n");
#define DEV(x) auto x=(PFN_##x)vkGetDeviceProcAddr(d,#x); if(!x){fprintf(stderr,"missing %s\n",#x);return 1;}
   DEV(vkGetDeviceQueue);DEV(vkCreateFence);DEV(vkDestroyFence);DEV(vkWaitForFences);DEV(vkQueueSubmit);DEV(vkDestroyDevice);
   DEV(vkCreateCommandPool);DEV(vkDestroyCommandPool);DEV(vkAllocateCommandBuffers);DEV(vkBeginCommandBuffer);DEV(vkEndCommandBuffer);
   VkQueue queue=nullptr;vkGetDeviceQueue(d,q,0,&queue);if(!queue)return 1;
   VkFence fence{};VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};OK(vkCreateFence(d,&fi,nullptr,&fence));
   VkCommandPool pool{};
   VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pi.queueFamilyIndex=q;OK(vkCreateCommandPool(d,&pi,nullptr,&pool));
   VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};ai.commandPool=pool;ai.commandBufferCount=1;
   VkCommandBuffer cb{};OK(vkAllocateCommandBuffers(d,&ai,&cb));
   VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};OK(vkBeginCommandBuffer(cb,&bi));OK(vkEndCommandBuffer(cb));
   VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=1;si.pCommandBuffers=&cb;
   OK(vkQueueSubmit(queue,1,&si,fence));fprintf(stderr,"Submit OK\n");
   OK(vkWaitForFences(d,1,&fence,1,2000000000));fprintf(stderr,"Fence OK\n");
   vkDestroyFence(d,fence,nullptr);vkDestroyCommandPool(d,pool,nullptr);vkDestroyDevice(d,nullptr);vkDestroyInstance(instance,nullptr);
   FreeLibrary(m);
   return 0;
}
