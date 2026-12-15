// Windows read-only adapter properties. No VkDevice, workloads or MMIO.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include <cstdio>
#include <cstring>
#include <vector>
int main(){
    auto lib=LoadLibraryExW(L"vulkan-1.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!lib) return 2;
#define LOAD(n) auto n=reinterpret_cast<PFN_##n>(GetProcAddress(lib,#n)); if(!n) return 3
    LOAD(vkCreateInstance); LOAD(vkDestroyInstance); LOAD(vkEnumeratePhysicalDevices);
    LOAD(vkEnumerateDeviceExtensionProperties); LOAD(vkGetPhysicalDeviceProperties2);
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName="X5 adapter properties"; app.apiVersion=VK_API_VERSION_1_1;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo=&app;
    VkInstance instance=nullptr;
    if(vkCreateInstance(&ci,nullptr,&instance)!=VK_SUCCESS) return 4;
    VkPhysicalDevice dev[16]; uint32_t n=16; int ok=0;
    if(vkEnumeratePhysicalDevices(instance,&n,dev)!=VK_SUCCESS) n=0;
    for(unsigned i=0;i<n;i++){
        VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        vkGetPhysicalDeviceProperties2(dev[i],&props);
        auto &id=props.properties;
        if(id.vendorID!=0x1002 || id.deviceID!=0x1900) continue;
        uint32_t num=0;
        if(vkEnumerateDeviceExtensionProperties(dev[i],nullptr,&num,nullptr)!=VK_SUCCESS || num>4096) continue;
        std::vector<VkExtensionProperties> ext(num);
        if(vkEnumerateDeviceExtensionProperties(dev[i],nullptr,&num,ext.data())!=VK_SUCCESS) continue;
        bool geom=false,active=false;
        for(auto &e:ext){
            if(!strcmp(e.extensionName,VK_AMD_SHADER_CORE_PROPERTIES_EXTENSION_NAME)) geom=true;
            if(!strcmp(e.extensionName,VK_AMD_SHADER_CORE_PROPERTIES_2_EXTENSION_NAME)) active=true;
        }
        if(!geom || !active){std::fprintf(stderr,"missing AMD geometry %d active %d\n",geom,active);continue;}
        VkPhysicalDeviceShaderCorePropertiesAMD hw{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_CORE_PROPERTIES_AMD};
        VkPhysicalDeviceShaderCoreProperties2AMD live{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_CORE_PROPERTIES_2_AMD};
        props.pNext=&hw;hw.pNext=&live;
        vkGetPhysicalDeviceProperties2(dev[i],&props);
        std::printf("{\"vendor\":%u,\"device\":%u,\"se\":%u,\"sa\":%u,\"cuPerArray\":%u,\"active\":%u,\"driver\":%u}\n",
            id.vendorID,id.deviceID,hw.shaderEngineCount,hw.shaderArraysPerEngineCount,
            hw.computeUnitsPerShaderArray,live.activeComputeUnitCount,id.driverVersion);
        ++ok;
    }
    vkDestroyInstance(instance,nullptr);
    FreeLibrary(lib);
    return ok==1?0:5;
}
