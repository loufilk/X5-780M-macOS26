// SPDX-License-Identifier: MIT
// Replay the actual C texture transfer encoders. The callbacks inspect Vulkan
// records only. No host pointer is passed as device memory to a Vulkan loader.
static const VkImage x5Image=(VkImage)(uintptr_t)31;
static const VkBuffer x5Buffer=(VkBuffer)(uintptr_t)32;
static unsigned x5Transitions,x5Barriers,x5Writes,x5Reads;
static VkBufferImageCopy x5Copy;
static VkImageMemoryBarrier x5Transition;
static void VKAPI_CALL record_barrier(VkCommandBuffer cb,VkPipelineStageFlags src,VkPipelineStageFlags dst,
    VkDependencyFlags dep,uint32_t n,const VkMemoryBarrier *mem,uint32_t b,const VkBufferMemoryBarrier *buffers,
    uint32_t images,const VkImageMemoryBarrier *img){
    assert(cb==primary && src && dst && !dep && !b && !buffers);
    if(images){
        assert(images==1 && img && !n && !mem && img->image==x5Image);
        x5Transition=*img;++x5Transitions;
    }else{
        assert(n==1 && mem && (mem->srcAccessMask&VK_ACCESS_MEMORY_WRITE_BIT));
        ++x5Barriers;
    }
}
static void VKAPI_CALL record_upload(VkCommandBuffer cb,VkBuffer b,VkImage im,VkImageLayout l,
                                      uint32_t count,const VkBufferImageCopy *v){
    assert(cb==primary && im==x5Image && b==x5Buffer && count==1 && l==VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    x5Copy=*v;++x5Writes;
}
static void VKAPI_CALL record_read(VkCommandBuffer cb,VkImage im,VkImageLayout l,VkBuffer b,
                                    uint32_t count,const VkBufferImageCopy *v){
    assert(cb==primary && im==x5Image && b==x5Buffer && count==1 && l==VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    x5Copy=*v;++x5Reads;
}
static void transfer_cases(void){
    pvkCmdPipelineBarrier=record_barrier;
    pvkCmdCopyBufferToImage=record_upload;
    pvkCmdCopyImageToBuffer=record_read;
    nvk_cmdbuf c={0};c.cb=primary;
    nvk_image img={0};img.img=(void *)x5Image;img.fmt=VK_FORMAT_B8G8R8A8_UNORM;
    img.w=256;img.h=144;img.mips=6;img.layers=16;img.bpp=4;
    nvk_buffer buffer={0};buffer.buf=(void *)x5Buffer;buffer.size=1048576;
    unsigned cases=0;
    for(unsigned vol=0;vol<=1;vol++)for(unsigned level=0;level<6;level++){
        img.mtl_type=vol?7:3;
        const unsigned depth=vol?(level<4?16u>>level:1):16;
        unsigned w=img.w>>level,h=img.h>>level;
        for(unsigned layer=0;layer<depth;layer++){
            assert(!nvmtl_vk_cmd_copy_buffer_to_image_level_layer(&c,&buffer,256,1280,&img,0,0,w,h,level,layer));
            assert(img.layout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            assert(x5Copy.bufferRowLength==320 && x5Copy.bufferOffset==256 && x5Copy.imageExtent.width==w);
            assert(!nvmtl_vk_cmd_copy_image_to_buffer_level_layer(&c,&img,0,0,w,h,&buffer,512,1536,level,layer));
            assert(img.layout==VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            assert(x5Copy.bufferOffset==512 && x5Copy.bufferRowLength==384 && x5Copy.imageExtent.height==h);
            assert(x5Copy.imageOffset.z==(vol?(int)layer:0));
            assert(x5Copy.imageSubresource.baseArrayLayer==(vol?0:layer));
            assert(x5Copy.imageSubresource.mipLevel==level && x5Copy.imageSubresource.layerCount==1);
            assert(x5Transition.subresourceRange.layerCount==(vol?1u:16u));
            ++cases;
        }
        assert(nvmtl_vk_cmd_copy_image_to_buffer_level_layer(&c,&img,0,0,w,h,&buffer,512,1536,level,depth));
        assert(nvmtl_vk_cmd_copy_buffer_to_image_level_layer(&c,&buffer,256,1280,&img,0,0,w+1,h,level,0));
    }
    assert(cases==128 && x5Reads==cases && x5Writes==cases && x5Transitions==3*cases && x5Barriers==4*cases);
    puts("128 native transfer pairs, 384 image transitions, 24 bad ranges blocked");
    img.mtl_type=7;img.w=13;img.h=11;img.layers=7;img.mips=1;
    img.fmt=VK_FORMAT_BC7_UNORM_BLOCK;img.bpp=16;img.bw=4;img.bh=4;
    buffer.size=64+3*192;
    X5Blit vol={0,0,1,13,11,3,0,0,0,0,7,64,64,0,buffer.size,1};
    X5CopyPlan p={0};
    assert(x5_nv_plan(&img,&buffer,vol,&p) && p.spacing==192 && p.rowTexels==16 && p.end==buffer.size);
    for(unsigned layer=0;layer<3;++layer){
        const uint64_t off=vol.offset+p.spacing*layer;
        assert(!nvmtl_vk_cmd_copy_buffer_to_image_level_layer(&c,&buffer,off,64,&img,0,0,13,11,0,layer+1));
        assert(!nvmtl_vk_cmd_copy_image_to_buffer_level_layer(&c,&img,0,0,13,11,&buffer,off,64,0,layer+1));
        assert(x5Copy.imageOffset.z==(int)layer+1 && x5Copy.bufferRowLength==16 && x5Copy.bufferOffset==off);
    }
    const unsigned before=x5Writes+x5Reads+x5Transitions+x5Barriers;
    vol.perImage=176;assert(!x5_nv_plan(&img,&buffer,vol,&p));vol.perImage=0;
    --buffer.size;--vol.length;assert(!x5_nv_plan(&img,&buffer,vol,&p));
    assert(nvmtl_vk_cmd_copy_buffer_to_image_level_layer(&c,&buffer,448,64,&img,0,0,13,11,0,3));
    assert(nvmtl_vk_cmd_copy_image_to_buffer_level_layer(&c,&img,0,0,13,11,&buffer,8,64,0,1));
    vol.length=++buffer.size;
    vol.z=5;assert(!x5_nv_plan(&img,&buffer,vol,&p));vol.z=1;
    vol.baseLevel=1;assert(!x5_nv_plan(&img,&buffer,vol,&p));vol.baseLevel=0;
    img.samples=2;assert(!x5_nv_plan(&img,&buffer,vol,&p));img.samples=1;
    assert(x5Writes+x5Reads+x5Transitions+x5Barriers==before);
    puts("Three compressed slices and seven refusals before encoding");
}
