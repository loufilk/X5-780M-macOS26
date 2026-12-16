// SPDX-License-Identifier: MIT
// The compiler sees the same begin, pool-cache and release functions as the plugin.
// Limit this host fixture to a single serial encoder and one cached pool at a time.
#include "nvmtl_cmd_refusal.h"
#define NVMTL_KEEP 1u
static pthread_mutex_t g_keep_lock=PTHREAD_MUTEX_INITIALIZER;
static VkCommandPool g_keep_pool[NVMTL_KEEP];
static unsigned g_keep_npool;
static _Atomic uint64_t g_cmd_begun;
static PFN_vkFreeCommandBuffers pvkFreeCommandBuffers;
static PFN_vkCreateQueryPool pvkCreateQueryPool;
static PFN_vkGetCalibratedTimestampsEXT pvkGetCalibratedTimestampsEXT;
static PFN_vkCmdResetQueryPool pvkCmdResetQueryPool;
#ifndef X5_UNIT
static uint32_t g_qfam;
static PFN_vkCreateCommandPool pvkCreateCommandPool;
static PFN_vkDestroyCommandPool pvkDestroyCommandPool;
static PFN_vkAllocateCommandBuffers pvkAllocateCommandBuffers;
static PFN_vkBeginCommandBuffer pvkBeginCommandBuffer;
#endif
int nvmtl_vk_init(void){return g_state==1?0:-1;}
void nvmtl_perf_note(int what,uint64_t t0,uint64_t bytes){(void)what;(void)t0;(void)bytes;}
static VkQueryPool nvmtl_tspool_pop(void){return VK_NULL_HANDLE;}
#include "CommandPool.inc"

#ifdef X5_UNIT
static void *refusal_worker(void *unused){
    (void)unused;
    for(unsigned i=1;i<=4096;i++)
        for(unsigned k=1;k<=4;k++)assert(nvmtl_cmd_refused((nvmtl_refusal)k,-(int)k-20)==-1);
    return NULL;
}
static void refusal_cases(void){
    uint64_t out[4]={1,2,3,4};
    unsigned before=logCalls;
    assert(x5_metal_refusals_v1(NULL,4)==-1 && x5_metal_refusals_v1(out,3)==-1 && out[0]==1);
    assert(nvmtl_cmd_refused(NVMTL_REFUSE_NONE,0)==-1 && nvmtl_cmd_refused((nvmtl_refusal)5,0)==-1);
    assert(!x5_metal_refusals_v1(out,4));
    for(unsigned i=0;i<4;i++)assert(!out[i]);
    pthread_t t[4];
    for(unsigned i=0;i<4;i++)assert(!pthread_create(&t[i],NULL,refusal_worker,NULL));
    for(unsigned i=0;i<4;i++)assert(!pthread_join(t[i],NULL));
    assert(!x5_metal_refusals_v1(out,4));
    for(unsigned i=0;i<4;i++)assert((out[i]>>32)==16384 && (int32_t)out[i]==-(int)i-21);
    x5Refused[2]=UINT64_MAX;
    assert(nvmtl_cmd_refused(NVMTL_REFUSE_ALLOC,-20)==-1);
    assert(!x5_metal_refusals_v1(out,4) && (out[2]>>32)==UINT32_MAX && (int32_t)out[2]==-20);
    assert(logCalls==before);
    for(unsigned i=0;i<4;i++)x5Refused[i]=0;
    puts("65536 concurrent Metal refusals, zero logger entries");
}
enum AllocationCase {DOWN,NO_POOL,NULL_POOL,LOST_POOL,NO_CMD,NULL_CMD,LOST_CMD,NO_BEGIN,LOST_BEGIN,
                     LOST_TIMER,NO_TIMER,ALLOCATED};
static enum AllocationCase setup_fault;
static unsigned buffers_freed;
static VkResult VKAPI_CALL new_pool(VkDevice dev,const VkCommandPoolCreateInfo *ci,
                                    const VkAllocationCallbacks *allocator,VkCommandPool *p){
    assert(ci->flags==VK_COMMAND_POOL_CREATE_TRANSIENT_BIT && !*p);
    if(setup_fault==NO_POOL)return VK_ERROR_OUT_OF_HOST_MEMORY;
    if(setup_fault==NULL_POOL)return VK_SUCCESS;
    if(setup_fault==LOST_POOL)return VK_ERROR_DEVICE_LOST;
    return pool_make(dev,ci,allocator,p);
}
static VkResult VKAPI_CALL new_cmd(VkDevice dev,const VkCommandBufferAllocateInfo *info,VkCommandBuffer *cmd){
    assert(info->level==VK_COMMAND_BUFFER_LEVEL_PRIMARY && !*cmd);
    if(setup_fault==NO_CMD)return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    if(setup_fault==NULL_CMD)return VK_SUCCESS;
    if(setup_fault==LOST_CMD)return VK_ERROR_DEVICE_LOST;
    return allocate(dev,info,cmd);
}
static VkResult VKAPI_CALL start_cmd(VkCommandBuffer command,const VkCommandBufferBeginInfo *info){
    assert(info->flags==VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    if(setup_fault==NO_BEGIN)return VK_ERROR_OUT_OF_HOST_MEMORY;
    if(setup_fault==LOST_BEGIN)return VK_ERROR_DEVICE_LOST;
    return start(command,info);
}
static void VKAPI_CALL free_cmd(VkDevice d,VkCommandPool p,uint32_t n,const VkCommandBuffer *c){
    assert(d==g_dev && n==1 && *c==primary && p==fake_pool);
    ++buffers_freed;
}
static VkResult VKAPI_CALL new_timer(VkDevice d,const VkQueryPoolCreateInfo *info,
                                     const VkAllocationCallbacks *a,VkQueryPool *out){
    assert(d==g_dev && info->queryCount==2 && !a && !*out);
    return setup_fault==LOST_TIMER?VK_ERROR_DEVICE_LOST:VK_ERROR_OUT_OF_HOST_MEMORY;
}
// Timing capability checks succeed. The injected query allocation error must
// prevent the driver from calling any of these functions with an invalid pool.
static VkResult VKAPI_CALL unexpected_clock(VkDevice dev,uint32_t count,const VkCalibratedTimestampInfoEXT *infos,
                                             uint64_t *times,uint64_t *devn){
    (void)dev;(void)count;(void)infos;(void)times;(void)devn;abort();
}
static void VKAPI_CALL unexpected_reset(VkCommandBuffer cmd,VkQueryPool p,uint32_t start,uint32_t count){
    (void)cmd;(void)p;(void)start;(void)count;abort();
}
static void VKAPI_CALL unexpected_stamp(VkCommandBuffer cmd,VkPipelineStageFlagBits stage,VkQueryPool p,uint32_t index){
    (void)cmd;(void)stage;(void)p;(void)index;abort();
}
static VkResult VKAPI_CALL unexpected_results(VkDevice dev,VkQueryPool p,uint32_t start,uint32_t count,
                                              size_t size,void *data,VkDeviceSize stride,VkQueryResultFlags flags){
    (void)dev;(void)p;(void)start;(void)count;(void)size;(void)data;(void)stride;(void)flags;abort();
}
static void VKAPI_CALL unexpected_drop(VkDevice dev,VkQueryPool p,const VkAllocationCallbacks *allocator){
    (void)dev;(void)p;(void)allocator;abort();
}
static void allocation_cases(void){
    pvkCreateCommandPool=new_pool;pvkAllocateCommandBuffers=new_cmd;
    pvkBeginCommandBuffer=start_cmd;pvkFreeCommandBuffers=free_cmd;allocate_fail=0;
    assert(nvmtl_vk_cmd_begin(NULL,NULL)==-1);
    for(setup_fault=DOWN;setup_fault<=ALLOCATED;setup_fault++){
        int timers=setup_fault==LOST_TIMER || setup_fault==NO_TIMER;
        pvkGetCalibratedTimestampsEXT=timers?unexpected_clock:NULL;
        pvkCmdResetQueryPool=unexpected_reset;
        pvkCmdWriteTimestamp=unexpected_stamp;
        pvkGetQueryPoolResults=unexpected_results;
        pvkCreateQueryPool=new_timer;
        pvkDestroyQueryPool=unexpected_drop;
        g_timestamp_bits=64;g_state=setup_fault==DOWN?-1:1;
        pool_freed=buffers_freed=0;witness=1;
        nvk_cmdbuf c;memset(&c,0x55,sizeof c);
        int result=nvmtl_vk_cmd_begin(NULL,&c);
        if(setup_fault>=NO_TIMER){
            assert(!result && g_state==1 && c.cb==primary && c.pool==fake_pool && !c.timing_pool);
            assert(!c.x5Descriptors);
            c.x5Descriptors=malloc(256);assert(c.x5Descriptors);
            x5_command_release(&c,-1);
            assert(!c.x5Descriptors);
            assert(c.cb && c.pool && !pool_freed && !buffers_freed);
            x5_command_release(&c,1);
            assert(!c.cb && !c.pool && !pool_freed && buffers_freed==1 && g_keep_npool==1);
            assert(!nvmtl_vk_cmd_begin(NULL,&c) && !g_keep_npool);
            c.x5Descriptors=malloc(256);assert(c.x5Descriptors);
            x5_command_release(&c,0);x5_command_release(&c,0);
            assert(!c.x5Descriptors);
            assert(!c.pool && !c.cb && pool_freed==1 && buffers_freed==2);
        }else{
            assert(result==-1 && !c.cb && !c.pool && !c.timing_pool && !buffers_freed);
            assert(pool_freed==(unsigned)(setup_fault>=NO_CMD));
            int terminal=setup_fault==DOWN || setup_fault==LOST_POOL || setup_fault==LOST_CMD ||
                         setup_fault==LOST_BEGIN || setup_fault==LOST_TIMER;
            assert((g_state==-1)==terminal);
            if(terminal){
                unsigned count=pool_freed;
                assert(nvmtl_vk_cmd_begin(NULL,&c)==-1 && pool_freed==count && !c.pool && !c.cb);
            }
        }
    }
    assert(g_cmd_begun==4);
    puts("Twelve Metal allocation cases and command pool reuse verified");
}
#endif
