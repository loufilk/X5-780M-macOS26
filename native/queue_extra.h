// SPDX-License-Identifier: MIT
// Included by the standalone Metal queue test only.
static nvk_image g_dummyImg,g_dummyStex;
static uint32_t g_qfam=0;
static unsigned pool_freed,cleared,bound;
static int allocate_fail;
static VkCommandPool fake_pool=(VkCommandPool)(uintptr_t)71;
static VkResult VKAPI_CALL pool_make(VkDevice d,const VkCommandPoolCreateInfo *ci,const VkAllocationCallbacks *a,VkCommandPool *p){
    assert(d==g_dev && !a && !ci->queueFamilyIndex);
    if(fault==POOL_EMPTY)return VK_SUCCESS;
    if(fault==CREATE_LOST)return VK_ERROR_DEVICE_LOST;
    *p=fake_pool;return VK_SUCCESS;
}
static void VKAPI_CALL pool_free(VkDevice d,VkCommandPool p,const VkAllocationCallbacks *a){
    assert(d==g_dev && !a && p==fake_pool);++pool_freed;
}
static VkResult VKAPI_CALL allocate(VkDevice d,const VkCommandBufferAllocateInfo *ai,VkCommandBuffer *cb){
    assert(d==g_dev && ai->commandPool==fake_pool && ai->commandBufferCount==1);
    if(fault==CMD_EMPTY)return VK_SUCCESS;
    if(fault==CMD_LOST)return VK_ERROR_DEVICE_LOST;
    if(allocate_fail)return VK_ERROR_OUT_OF_HOST_MEMORY;
    *cb=primary;return VK_SUCCESS;
}
static VkResult VKAPI_CALL start(VkCommandBuffer cb,const VkCommandBufferBeginInfo *bi){
    assert(cb==primary && bi->sType==VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
    return fault==BEGIN_LOST?VK_ERROR_DEVICE_LOST:VK_SUCCESS;
}
static void VKAPI_CALL clear_image(VkCommandBuffer cb,VkImage img,VkImageLayout layout,const VkClearColorValue *color,
                                    uint32_t n,const VkImageSubresourceRange *ranges){
    assert(cb==primary && img && layout==VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && n==1 && ranges->levelCount==1);
    for(unsigned i=0;i<4;i++)assert(!color->uint32[i]);
    ++cleared;
}
static void VKAPI_CALL image_barrier(VkCommandBuffer cb,VkPipelineStageFlags from,VkPipelineStageFlags to,
    VkDependencyFlags deps,uint32_t n,const VkMemoryBarrier *m,uint32_t count,const VkBufferMemoryBarrier *buf,
    uint32_t num,const VkImageMemoryBarrier *img){
    assert(cb==primary && from && to && !deps && !n && !m && !count && !buf && num==1 && img->image);
}
static VkResult VKAPI_CALL aux_submit(VkQueue q,uint32_t count,const VkSubmitInfo *si,VkFence f){
    assert(q==g_queue && count==1 && si->commandBufferCount==1 && f==marker && si->pCommandBuffers[0]==primary);
    return fault==SUBMIT?VK_ERROR_DEVICE_LOST:VK_SUCCESS;
}
static VkResult VKAPI_CALL bind_call(VkQueue q,uint32_t n,const VkBindSparseInfo *b,VkFence f){
    assert(q==g_queue && n==1 && f==marker && b->bufferBindCount==1);
    const VkSparseBufferMemoryBindInfo *desc=b->pBufferBinds;
    assert(desc->bindCount==2 && !desc->pBinds[0].memory && desc->pBinds[1].memory);
    ++bound;return fault==SUBMIT?VK_ERROR_DEVICE_LOST:VK_SUCCESS;
}
static PFN_vkCreateCommandPool pvkCreateCommandPool=pool_make;
static PFN_vkDestroyCommandPool pvkDestroyCommandPool=pool_free;
static PFN_vkAllocateCommandBuffers pvkAllocateCommandBuffers=allocate;
static PFN_vkBeginCommandBuffer pvkBeginCommandBuffer=start;
static PFN_vkCmdClearColorImage pvkCmdClearColorImage=clear_image;
#include "ExtraSubmits.inc"
static void auxiliary(void){
    pvkQueueSubmit=aux_submit;pvkQueueBindSparse=bind_call;pvkCmdPipelineBarrier=image_barrier;
    g_dummyImg.img=g_dummyImg.view=(void *)(uintptr_t)5;
    g_dummyStex.img=g_dummyStex.view=(void *)(uintptr_t)6;
    for(unsigned i=0;i<15;i++){
        const enum Fault cases[]={OK,CREATE,MAIN_END,SUBMIT,LOST,STALL,ENCODE,
            POOL_EMPTY,CMD_EMPTY,CREATE_LOST,CMD_LOST,BEGIN_LOST,END_LOST,FENCE_EMPTY,FENCE_LOST};
        fault=cases[i];allocate_fail=fault==ENCODE;
        g_dummyImg.layout=g_dummyStex.layout=0;
        g_state=1;pool_freed=destroyed=cleared=waits=0;
        int status=nvmtl_vk_zero_dummies();
        if(fault==OK){
            assert(!status && cleared==2 && destroyed==1 && pool_freed==1 && g_state==1);
            assert(g_dummyImg.layout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && g_dummyStex.layout==VK_IMAGE_LAYOUT_GENERAL);
        }else{
            assert(status && !g_dummyImg.layout && !g_dummyStex.layout && !destroyed);
            int submitted=fault==SUBMIT || fault==LOST || fault==STALL;
            int lost=fault==CREATE_LOST || fault==CMD_LOST || fault==BEGIN_LOST || fault==END_LOST || fault==FENCE_LOST;
            assert(pool_freed==(unsigned)(!submitted && fault!=POOL_EMPTY && fault!=CREATE_LOST));
            assert((g_state==-1)==(submitted || lost));
            if(!submitted)assert(!waits);
            if(fault==POOL_EMPTY || fault==CMD_EMPTY || fault==CREATE_LOST || fault==CMD_LOST || fault==BEGIN_LOST)
                assert(!cleared);
        }
    }
    for(unsigned i=0;i<7;i++){
        const enum Fault cases[]={OK,CREATE,SUBMIT,LOST,STALL,FENCE_LOST,FENCE_EMPTY};
        fault=cases[i];g_state=1;destroyed=bound=waits=0;
        int result=nvmtl_vk_sparse_bind((VkBuffer)(uintptr_t)8,1,(VkDeviceMemory)(uintptr_t)9,65536);
        assert(bound==(unsigned)(fault!=CREATE && fault!=FENCE_EMPTY && fault!=FENCE_LOST));
        if(!bound)assert(!waits);
        if(fault==OK)assert(!result && destroyed==1 && g_state==1);
        else if(fault==CREATE || fault==FENCE_EMPTY)assert(result==-1 && !destroyed && g_state==1);
        else assert(result==-2 && g_state==-1 && !destroyed);
    }
    fault=OK;g_state=1;bound=destroyed=waits=0;
    VkBuffer b=(VkBuffer)(uintptr_t)8;
    VkDeviceMemory m=(VkDeviceMemory)(uintptr_t)9;
    assert(nvmtl_vk_sparse_bind(b,0,NULL,65536)==-1);
    assert(nvmtl_vk_sparse_bind(NULL,1,m,65536)==-1);
    assert(nvmtl_vk_sparse_bind(b,1,m,0)==-1);
    g_state=-1;
    assert(nvmtl_vk_sparse_bind(b,1,m,65536)==-2 && !bound && !waits && !destroyed);
    g_state=1;
    puts("Fifteen fallback image and eleven sparse binding cases passed");
}

// The driver sees one queue, even when uploads and sparse residency race.
static _Atomic unsigned x5Inside,x5Calls,x5Halt;
static VkResult x5_enter_queue(VkQueue q,uint32_t count,VkFence f){
    assert(q==g_queue && count==1 && f==marker && atomic_fetch_add(&x5Inside,1)==0);
    unsigned id=atomic_fetch_add(&x5Calls,1)+1;
    assert(atomic_fetch_sub(&x5Inside,1)==1);
    return id==x5Halt?VK_ERROR_DEVICE_LOST:VK_SUCCESS;
}
static VkResult VKAPI_CALL qcmd(VkQueue q,uint32_t n,const VkSubmitInfo *si,VkFence f){
    assert(si && si->sType==VK_STRUCTURE_TYPE_SUBMIT_INFO);
    return x5_enter_queue(q,n,f);
}
static VkResult VKAPI_CALL qbind(VkQueue q,uint32_t n,const VkBindSparseInfo *si,VkFence f){
    assert(si && si->sType==VK_STRUCTURE_TYPE_BIND_SPARSE_INFO);
    return x5_enter_queue(q,n,f);
}
static void *mix_queue(void *p){
    VkSubmitInfo cmd={VK_STRUCTURE_TYPE_SUBMIT_INFO};
    VkBindSparseInfo bind={VK_STRUCTURE_TYPE_BIND_SPARSE_INFO};
    unsigned *ok=p;
    for(unsigned i=0;i<256;i++){
        VkResult r=x5_queue_issue(i%2?&cmd:NULL,i%2?NULL:&bind,marker);
        if(r==VK_SUCCESS)++*ok;
        else assert(r==VK_ERROR_DEVICE_LOST);
    }
    return NULL;
}
static void queue_race(void){
    pvkQueueSubmit=qcmd;pvkQueueBindSparse=qbind;
    VkSubmitInfo cmd={VK_STRUCTURE_TYPE_SUBMIT_INFO};
    VkBindSparseInfo bind={VK_STRUCTURE_TYPE_BIND_SPARSE_INFO};
    assert(x5_queue_issue(&cmd,&bind,marker)==VK_ERROR_INITIALIZATION_FAILED);
    assert(x5_queue_issue(NULL,NULL,marker)==VK_ERROR_INITIALIZATION_FAILED);
    assert(x5_queue_issue(&cmd,NULL,NULL)==VK_ERROR_INITIALIZATION_FAILED);
    assert(!x5Calls);
    for(unsigned round=0;round<2;round++){
        g_state=1;x5Calls=0;x5Halt=round?513:0;
        unsigned ok[8]={0},total=0;
        pthread_t t[8];
        for(unsigned i=0;i<8;++i)assert(!pthread_create(&t[i],NULL,mix_queue,ok+i));
        for(unsigned i=0;i<8;++i){assert(!pthread_join(t[i],NULL));total+=ok[i];}
        assert(x5Calls==(round?513u:2048u) && total==(round?512u:2048u));
        assert(!x5Inside && g_state==(round?-1:1));
    }
    g_state=1;
    puts("4096 mixed queue attempts, loss blocked all later dispatches");
}
