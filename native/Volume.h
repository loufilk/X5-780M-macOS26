// SPDX-License-Identifier: MIT
#pragma once
#include <vulkan/vulkan.h>
// The direct Vulkan control uses a single three-slice region. The plugin
// fixture records three separate copies with the same logical addresses.
typedef struct {
    VkFormat format;
    uint32_t aspect,volume,block,bytes,rows,active;
    uint32_t srcPitch,srcRows,dstPitch,dstRows;
} X5Plane;
enum {X5_PLANE_BUFFER=16384,X5_SRC=256,X5_DST=8448,X5_PLANE_COUNT=4};
static inline X5Plane x5_plane(unsigned index){
    static const X5Plane cases[X5_PLANE_COUNT]={
        {VK_FORMAT_R8G8B8A8_UNORM,1,1,1,4,11,52,80,12,112,12},
        {VK_FORMAT_BC7_UNORM_BLOCK,1,0,4,16,3,64,96,4,128,4},
        {VK_FORMAT_D32_SFLOAT_S8_UINT,2,0,1,4,11,52,80,12,112,12},
        {VK_FORMAT_D32_SFLOAT_S8_UINT,4,0,1,1,11,13,32,13,48,13}
    };
    return cases[index];
}
