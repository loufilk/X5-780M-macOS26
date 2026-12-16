// SPDX-License-Identifier: MIT
// Queue methods are generated unchanged from the pinned plugin at build time.
// Replace unrelated encoder/query services, never Vulkan entry points in integrated mode.
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <vulkan/vulkan.h>
typedef uint32_t mach_port_t;
#include "nvmtl_vk.h"
#include "X5Budget.h"
#include "X5Metal.h"
#include "MetalTypes.inc"
#include "AirRegion.h"
#define NVMTL_WSEQ_BLIND 0xffffffffu
#define F(name) static PFN_vk##name pvk##name
F(QueueBindSparse);F(QueueSubmit);F(EndCommandBuffer);F(CreateFence);F(DestroyFence);F(WaitForFences);
F(CmdWriteTimestamp);F(CmdPipelineBarrier);F(GetQueryPoolResults);F(DestroyQueryPool);
#undef F
static PFN_vkCmdCopyImageToBuffer pvkCmdCopyImageToBuffer;
static PFN_vkCmdCopyBufferToImage pvkCmdCopyBufferToImage;
static int g_sample_locations;
#include "Transfers.inc"
static VkDevice g_dev;
static VkQueue g_queue;
static VkPhysicalDeviceLimits g_lim;
static _Atomic int g_state=1;
static _Atomic long g_slow_submit_ms;
static _Atomic uint64_t g_submit_wait_ns,g_submit_waits;
static unsigned g_peak_sets,g_peak_fbs,g_ndescPools,g_timestamp_bits=64;
static uint64_t g_pt_seq,g_pre_fail,g_pre_subs,g_pre_copies,g_pre_fills,g_pre_bytes;
static _Atomic uint64_t g_cmd_submitted,g_cmd_abandoned;
static _Thread_local int g_perf_kind;
static _Thread_local nvmtl_prologue *g_pre_cur;
static pthread_mutex_t nvmtl_submit_mutex=PTHREAD_MUTEX_INITIALIZER;
void (*nvmtl_pre_submit_hook)(void);
void (*nvmtl_pre_release_hook)(void *);
static unsigned retired;
static uint32_t witness;
static int verdict=1;
static const char *getprogname(void){return "WindowServer";}
#ifdef X5_UNIT
static _Atomic unsigned logCalls;
static void nvlog(const char *fmt,...){(void)fmt;++logCalls;}
#else
static void nvlog(const char *fmt,...){(void)fmt;}
#endif
// Fixtures supply prebuilt pipelines and descriptor sets. The dispatch planner and encoder are real.
static PFN_vkCmdBindPipeline pvkCmdBindPipeline;
static PFN_vkCmdPushConstants pvkCmdPushConstants;
static PFN_vkCmdDispatch pvkCmdDispatch;
static PFN_vkCmdDispatchIndirect pvkCmdDispatchIndirect;
static PFN_vkCmdBindDescriptorSets pvkCmdBindDescriptorSets;
static VkDescriptorSet snapshots[2],g_heapSet;
static uint32_t variant[3];
#ifdef X5_UNIT
static uint32_t shape[8][3],shapeIndex,failAt,snapshotCount;
#endif
static int nvmtl_table_ubo(void){return 0;}
static nvk_pipeline *nvmtl_align_guard_pick(nvk_cmdbuf *c,nvk_pipeline *p){return c && !p->ag_req?p:NULL;}
static VkDescriptorSet nvmtl_snapshot_set_c(nvk_cmdbuf *c,uint32_t i,const nvk_pipeline *p){
    assert(c && p && i<2);
#ifdef X5_UNIT
    snapshotCount++;
#endif
    return snapshots[i];
}
#ifdef X5_EDGE_QUEUE
static VkPipeline edgeSelect(nvk_pipeline *p,const uint32_t local[3]);
#endif
static VkPipeline nvmtl_compute_variant(nvk_pipeline *p,const uint32_t l[3]){
#ifdef X5_UNIT
    assert(p && shapeIndex<8);
    uint32_t *stored=shape[shapeIndex++];
    memcpy(stored,l,sizeof variant);
    return shapeIndex==failAt?VK_NULL_HANDLE:(VkPipeline)stored;
#elif defined(X5_EDGE_QUEUE)
    return edgeSelect(p,l);
#else
    memcpy(variant,l,sizeof variant);return (VkPipeline)p->pipe;
#endif
}
#include "Compute.inc"
static void nvmtl_subwho_note(const char *who,int event){(void)who;(void)event;}
static void x5_command_release(nvk_cmdbuf *c,int keep);
static void nvmtl_cmd_retire(nvk_cmdbuf *c){
    assert(c->cb);
#ifdef X5_UNIT
    c->cb=NULL;
#else
    assert(c->pool && !c->timing_pool);
    x5_command_release(c,1);
    assert(!c->pool && !c->cb);
#endif
    ++retired;
}
static int nvmtl_counter_flush(nvk_cmdbuf *c){(void)c;return 0;}
static int nvmtl_counter_reset_finish(nvk_cmdbuf *c,VkCommandBuffer *cb){(void)c;*cb=NULL;return 0;}
static nvmtl_gpu_clock nvmtl_clock_snapshot(void){return (nvmtl_gpu_clock){0};}
uint64_t nvmtl_perf_now(void){return 0;}
static void nvmtl_perf_submit(unsigned n,const uint64_t *times){(void)n;(void)times;}
static int nvmtl_prologue_on(void){return 1;}
static int nvmtl_keep_on(void){
#ifdef X5_UNIT
    return !!witness;
#else
    return 1;
#endif
}
static uint32_t nvmtl_wit_record(nvk_cmdbuf *c){(void)c;return witness;}
static int nvmtl_keep_verdict(uint32_t seq){assert(seq==witness);return verdict;}
static void nvmtl_wit_control(uint32_t seq){assert(seq==witness);}
static int nvmtl_rp_light(void){return 1;}
int nvmtl_vk_interval_seconds(const nvmtl_gpu_interval *t,double *a,double *b){
    (void)t;(void)a;(void)b;assert(0);return -1;
}
#define CLOCK_UPTIME_RAW 0
#ifndef CLOCK_MONOTONIC_RAW
#define CLOCK_MONOTONIC_RAW 1
#endif
#ifdef X5_UNIT
static uint64_t now;
static uint64_t clock_gettime_nsec_np(int which){(void)which;return now;}
#else
static uint64_t clock_gettime_nsec_np(int which){
    (void)which;struct timespec t;
    assert(!clock_gettime(CLOCK_MONOTONIC,&t));
    return (uint64_t)t.tv_sec*1000000000ull+t.tv_nsec;
}
#endif
#include "MetalSubmit.inc"
#ifdef X5_UNIT
enum Fault {OK,ENCODE,SKIPPED,OPEN_PASS,MAIN_END,END_LOST,CREATE,FENCE_EMPTY,FENCE_LOST,PRE_ERROR,PRE_SKIPPED,PRE_PASS,PRE_END,SUBMIT,LATE,STALL,LOST,NO_WITNESS,POOL_EMPTY,CMD_EMPTY,CREATE_LOST,CMD_LOST,BEGIN_LOST,FROZEN,BACKWARD,EARLY,PREEMPT};
static enum Fault fault;
static unsigned destroyed,published,dropped,waits;
static const VkCommandBuffer primary=(VkCommandBuffer)(uintptr_t)1;
static const VkCommandBuffer upload=(VkCommandBuffer)(uintptr_t)2;
static const VkFence marker=(VkFence)(uintptr_t)3;
static void stage(void){
    assert(g_pre_cur);
    g_pre_cur->begun=g_pre_cur->n=g_pre_cur->nhold=1;
    g_pre_cur->cb.cb=upload;
    g_pre_cur->cb.encoding_error=fault==PRE_ERROR;
    g_pre_cur->cb.skipped=fault==PRE_SKIPPED;
    g_pre_cur->cb.in_rp=fault==PRE_PASS;
    if(fault==PRE_ERROR)g_pre_cur->n=0;
    g_pre_cur->hold[0]=(void *)(uintptr_t)4;
}
static void drop(void *h){assert(h==(void *)(uintptr_t)4);++dropped;}
static VKAPI_ATTR VkResult VKAPI_CALL end(VkCommandBuffer cb){
    if(fault==END_LOST && cb==primary)return VK_ERROR_DEVICE_LOST;
    if((fault==MAIN_END && cb==primary) || (fault==PRE_END && cb==upload))return VK_ERROR_OUT_OF_HOST_MEMORY;
    return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL create(VkDevice d,const VkFenceCreateInfo *ci,const VkAllocationCallbacks *a,VkFence *f){
    assert(d==g_dev && !a && ci->sType==VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);
    assert(!*f);
    if(fault==FENCE_LOST)return VK_ERROR_DEVICE_LOST;
    if(fault==FENCE_EMPTY)return VK_SUCCESS;
    if(fault==CREATE)return VK_ERROR_OUT_OF_HOST_MEMORY;
    *f=marker;return VK_SUCCESS;
}
static VKAPI_ATTR void VKAPI_CALL destroy(VkDevice d,VkFence f,const VkAllocationCallbacks *a){
    assert(d==g_dev && f==marker && !a);++destroyed;
}
static VKAPI_ATTR void VKAPI_CALL barrier(VkCommandBuffer cb,VkPipelineStageFlags src,VkPipelineStageFlags dst,
    VkDependencyFlags dep,uint32_t n,const VkMemoryBarrier *mb,uint32_t b,const VkBufferMemoryBarrier *buffers,
    uint32_t i,const VkImageMemoryBarrier *images){
    assert(!dep && n==1 && !b && !buffers && !i && !images);
    if(cb==primary)assert(src==VK_PIPELINE_STAGE_ALL_COMMANDS_BIT && (dst&VK_PIPELINE_STAGE_HOST_BIT) &&
                          (mb->dstAccessMask&VK_ACCESS_HOST_READ_BIT));
    else assert(cb==upload && src==VK_PIPELINE_STAGE_TRANSFER_BIT && (mb->srcAccessMask&VK_ACCESS_TRANSFER_WRITE_BIT));
}
static VKAPI_ATTR VkResult VKAPI_CALL send_work(VkQueue q,uint32_t n,const VkSubmitInfo *si,VkFence f){
    assert(q==g_queue && n==1 && si->commandBufferCount==2 && f==marker);
    assert(si->pCommandBuffers[0]==upload && si->pCommandBuffers[1]==primary);
    ++published;return fault==SUBMIT?VK_ERROR_DEVICE_LOST:VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL finish(VkDevice d,uint32_t n,const VkFence *f,VkBool32 all,uint64_t ns){
    assert(d==g_dev && n==1 && *f==marker && all && ns>0 && ns<=10000000000ull);
    ++waits;
    if(fault==FROZEN){assert(waits<=5);return VK_TIMEOUT;}
    if(fault==BACKWARD){assert(waits==1);now=0;return VK_TIMEOUT;}
    if(fault==PREEMPT){assert(waits==1);now+=51000000000ull;return VK_TIMEOUT;}
    if(fault==EARLY && waits==1)return VK_TIMEOUT;
    now+=ns;
    if(fault==LOST)return VK_ERROR_DEVICE_LOST;
    if(fault==STALL || (fault==LATE && waits==1))return VK_TIMEOUT;
    return VK_SUCCESS;
}
struct Consumer {nvmtl_inflight *pending;int result;};
static void *consume(void *p){
    struct Consumer *c=p;
    c->result=nvmtl_vk_submit_finish(c->pending);
    return NULL;
}
static void compete(void){
    assert(nvmtl_vk_submit_finish(NULL)==-2 && nvmtl_vk_submit_begin_at(NULL,NULL,NULL)==-2);
    for(unsigned i=0;i<16;i++){
        fault=OK;g_state=1;witness=7;verdict=1;
        retired=destroyed=published=dropped=waits=0;now=0;
        nvk_cmdbuf cb={0};cb.cb=primary;
        nvmtl_inflight pending;
        assert(!nvmtl_vk_submit_begin_at(&cb,&pending,"compete"));
        struct Consumer workers[4]={0};
        pthread_t t[4];
        for(unsigned n=0;n<4;n++){
            workers[n].pending=&pending;
            assert(!pthread_create(&t[n],NULL,consume,&workers[n]));
        }
        unsigned winners=0;
        for(unsigned n=0;n<4;n++){
            assert(!pthread_join(t[n],NULL));
            if(!workers[n].result)winners++;
            else assert(workers[n].result==-2);
        }
        assert(winners==1 && waits==1 && retired==2 && destroyed==1 && dropped==1 && published==1);
    }
    puts("16 contested completions, one wait and one release each");
}
static void exercise(enum Fault mode){
    fault=mode;g_state=1;witness=7;verdict=mode==NO_WITNESS?-1:1;
    retired=destroyed=published=dropped=waits=0;
    now=mode==BACKWARD?1000:0;
    nvk_cmdbuf cb={0};cb.cb=primary;cb.encoding_error=mode==ENCODE;
    cb.skipped=mode==SKIPPED;cb.in_rp=mode==OPEN_PASS;
    nvmtl_inflight pending;
    int result=nvmtl_vk_submit_begin_at(&cb,&pending,"replay");
    if(!result)result=nvmtl_vk_submit_finish(&pending);
    unsigned previous=waits;
    assert(nvmtl_vk_submit_finish(&pending)==-2 && waits==previous);
    assert(!pthread_mutex_trylock(&nvmtl_submit_mutex));
    pthread_mutex_unlock(&nvmtl_submit_mutex);
    if(mode==OK || mode==LATE || mode==EARLY){
        assert(result==0 && retired==2 && published==1 && dropped==1 && destroyed==1 && g_state==1);
        assert(waits==(mode==OK?1u:2u));
    }else if(mode<=PRE_END){
        assert(result==-1 && !published && retired==1u+(mode>=PRE_ERROR) && g_state==((mode==END_LOST || mode==FENCE_LOST)?-1:1));
        assert(dropped==(unsigned)(mode>=PRE_ERROR) && destroyed==dropped && !waits);
    }else{
        assert(result==-2 && published==1 && !retired && !destroyed && !dropped && g_state<0);
        if(mode==STALL)assert(waits==5 && now==50000000000ull);
        assert(nvmtl_vk_submit_begin_at(&cb,&pending,"after-fault")==-2 && published==1);
    }
}
#include "meter_cases.h"
#include "compute_cases.h"
#include "indirect_cases.h"
#include "variant_cases.h"
#include "transfer_cases.h"
#include "queue_extra.h"
#include "command_pool.h"
#include "AsyncFinish.inc"
static unsigned stage_released;
void nvmtl_vk_buffer_destroy(nvk_buffer *b){assert(b && g_state==1);++stage_released;}
static void async_case(enum Fault mode){
    fault=mode;g_state=1;witness=1;verdict=1;stage_released=0;
    nvmtl_asyncup *a=calloc(1,sizeof *a);assert(a);
    a->cb.cb=primary;
    assert(!nvmtl_vk_submit_begin_at(&a->cb,&a->infl,"async"));
    nvmtl_asyncup_finish((uint64_t)(uintptr_t)a);
    if(mode==OK)assert(stage_released==1);
    else{
        assert(g_state==-1 && !stage_released && a->cb.cb==primary);
        free(a); // No GPU exists in the standalone unit process.
    }
}
int main(void){
    pvkEndCommandBuffer=end;pvkCreateFence=create;pvkDestroyFence=destroy;
    pvkCmdPipelineBarrier=barrier;pvkQueueSubmit=send_work;pvkWaitForFences=finish;
    nvmtl_pre_submit_hook=stage;nvmtl_pre_release_hook=drop;
    for(int i=0;i<=NO_WITNESS;i++)exercise((enum Fault)i);
    assert(g_cmd_submitted==5 && g_pre_fail==4 && g_cmd_abandoned==12);
    const uint64_t baseline=g_submit_wait_ns;
    g_slow_submit_ms=0;
    exercise(FROZEN);assert(waits==5);
    exercise(BACKWARD);assert(waits==1);
    assert(!g_slow_submit_ms && g_submit_wait_ns==baseline);
    exercise(EARLY);assert(waits==2 && g_slow_submit_ms==10000);
    exercise(PREEMPT);assert(waits==1 && g_slow_submit_ms==51000);
    exercise(OK);assert(g_slow_submit_ms==51000 && g_submit_wait_ns==baseline+71000000000ull);
    puts("Metal fence clock checks passed for frozen, backward, early and preempted waits");
    compete();
    async_case(OK);async_case(LOST);async_case(STALL);
    meter_cases();
    compute_cases();
    indirect_cases();
    variant_cases();
    transfer_cases();
    auxiliary();
    queue_race();
    refusal_cases();
    allocation_cases();
    puts("Async upload lifetime checks passed");
    puts("Eighteen Metal queue outcomes checked with simulated Vulkan responses");
}
#else
#include "command_pool.h"
// Host fixture only. One sequential owner. The production plugin uses a single family.
#include "X5Provider.h"
#include "X5Metal.h"
#include <math.h>
static PFN_vkCmdSetViewport pvkCmdSetViewport;
static PFN_vkCmdSetScissor pvkCmdSetScissor;
static PFN_vkCmdDraw pvkCmdDraw;
static PFN_vkCmdSetStencilReference pvkCmdSetStencilReference;
static PFN_vkCmdSetStencilWriteMask pvkCmdSetStencilWriteMask;
static PFN_vkCmdSetDepthWriteEnable pvkCmdSetDepthWriteEnable;
#include "Graphics.inc"
static X5Commands latest;
static X5Commands counts(void){
    X5Commands a={0};
    nvmtl_vk_cmd_counts(&a.begun,&a.submitted,&a.abandoned);
    return a;
}
static nvk_cmdbuf enc;
static unsigned allocated,reuses,drained,clips,draws,copies,rounds,computes;
// The offline AIR translator uses a different push ABI than the kext plugin translator.
// Adapt only the checked uniform compute kernel. Reject malformed parameters before dispatch.
static PFN_vkCmdPushConstants realPush;
static PFN_vkCmdDispatch realDispatch;
static uint32_t nextGroup,queuedBase,regionCount;
static int pendingRegion;
static VKAPI_ATTR void VKAPI_CALL push_region(VkCommandBuffer cb,VkPipelineLayout layout,VkShaderStageFlags stage,
                                              uint32_t off,uint32_t size,const void *data){
    uint32_t words[16];
    if(cb!=enc.cb || !layout || stage!=VK_SHADER_STAGE_COMPUTE_BIT || off || size!=48 || pendingRegion ||
       !x5_air_region(data,variant,words) || words[0]!=nextGroup || words[1] || words[2] || words[3]!=127 ||
       words[4]!=8192 || words[5]!=1 || words[6]!=1){enc.encoding_error=1;return;}
    queuedBase=words[0];pendingRegion=1;
    realPush(cb,layout,stage,0,sizeof words,words);
}
static VKAPI_ATTR void VKAPI_CALL dispatch_region(VkCommandBuffer cb,uint32_t x,uint32_t y,uint32_t z){
    if(cb!=enc.cb || enc.encoding_error || !pendingRegion || queuedBase!=nextGroup || nextGroup>=64 ||
       !x || x>64-nextGroup || y!=1 || z!=1){enc.encoding_error=1;return;}
    pendingRegion=0;nextGroup+=x;
    realDispatch(cb,x,y,z);++regionCount;
}
int x5_plugin_dispatch(VkCommandBuffer cb,VkPipeline pipe,VkPipelineLayout layout,VkDescriptorSet first,
                       VkDescriptorSet second,const VkPhysicalDeviceLimits *limits,uint32_t words,int air){
    if(!cb || enc.cb!=cb || !pipe || !layout || !first || !second || !limits ||
       words!=8192 || limits->maxComputeWorkGroupCount[0]<64 || g_state!=1)return -1;
    nvk_pipeline p={0};p.pipe=(void *)pipe;p.layout=(void *)layout;
    snapshots[0]=first;snapshots[1]=second;
    const uint32_t grid[3]={words,1,1},local[3]={128,1,1};
    memset(variant,0,sizeof variant);
    g_lim=*limits;
    if(air){
        // Emulate tighter device limits. Three workloads split into 1, 5 and 10 non-overlapping dispatches.
        const uint32_t cap[3]={64,13,7};
        if(computes>=3)return -1;
        g_lim.maxComputeWorkGroupCount[0]=cap[computes];
        pendingRegion=0;nextGroup=0;
        realPush=pvkCmdPushConstants;realDispatch=pvkCmdDispatch;
        pvkCmdPushConstants=push_region;pvkCmdDispatch=dispatch_region;
    }
    nvmtl_vk_cmd_dispatch_threads(&enc,&p,grid,local);
    if(air){
        pvkCmdPushConstants=realPush;pvkCmdDispatch=realDispatch;
        const uint32_t expected[3]={1,6,16};
        if(nextGroup!=64 || pendingRegion || regionCount!=expected[computes])enc.encoding_error=1;
    }
    snapshots[0]=snapshots[1]=VK_NULL_HANDLE;
    if(enc.encoding_error || enc.nobind || enc.skipped || memcmp(local,variant,sizeof variant))return -1;
    ++computes;
    return 0;
}
int x5_plugin_transfer(VkCommandBuffer cb,VkImage target,VkBuffer storage,uint32_t w,uint32_t h,
                       size_t size,size_t from,size_t to,uint32_t pitch){
    if(!cb || enc.cb!=cb || !target || !storage || copies!=rounds+1 || g_state!=1)return -1;
    nvk_image image={0};
    image.img=(void *)target;image.w=w;image.h=h;image.layout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    image.fmt=VK_FORMAT_B8G8R8A8_UNORM;image.bpp=4;image.mtl_type=2;image.mips=image.layers=image.samples=1;
    nvk_buffer b={0};b.buf=(void *)storage;b.size=size;
    if(nvmtl_vk_cmd_copy_buffer_to_image_level_layer(&enc,&b,from,pitch,&image,0,0,w,h,0,0) ||
       image.layout!=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL ||
       nvmtl_vk_cmd_copy_image_to_buffer_level_layer(&enc,&image,0,0,w,h,&b,to,pitch,0,0) ||
       image.layout!=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL || enc.encoding_error)return -1;
    ++rounds;
    return 0;
}
int x5_plugin_read(VkCommandBuffer cb,VkImage src,VkBuffer dst,uint32_t w,uint32_t h,size_t size,
                   size_t offset,uint32_t pitch){
    if(!cb || enc.cb!=cb || !src || !dst || g_state!=1)return -1;
    nvk_image image={0};
    image.img=(void *)src;image.w=w;image.h=h;
    image.layout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    image.fmt=VK_FORMAT_B8G8R8A8_UNORM;image.bpp=4;image.mtl_type=2;
    image.mips=image.layers=image.samples=1;
    nvk_buffer buffer={0};
    buffer.buf=(void *)dst;buffer.size=size;
    int r=nvmtl_vk_cmd_copy_image_to_buffer_level_layer(&enc,&image,0,0,w,h,&buffer,offset,pitch,0,0);
    if(r || enc.encoding_error || image.layout!=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)return -1;
    ++copies;
    return 0;
}
int x5_plugin_draw(VkCommandBuffer cb,uint32_t first){
    if(!cb || enc.cb!=cb || !enc.graphics_pipeline || enc.nobind || enc.skip_group ||
       enc.semu_layout || enc.encoding_error || clips!=draws+1 || g_state!=1)return -1;
    nvmtl_vk_cmd_draw(&enc,first,3,1,0);
    ++draws;
    return 0;
}
int x5_plugin_clip(VkCommandBuffer cb,VkPipeline pipe,uint32_t w,uint32_t h,const VkRect2D *sc){
    if(!cb || enc.cb!=cb || !pipe || !w || !h || !sc || g_state!=1)return -1;
    nvk_pipeline pipeline={0};
    pipeline.pipe=(void *)pipe;
    nvmtl_vk_cmd_bind_pipeline(&enc,&pipeline);
    nvmtl_vk_cmd_set_viewport(&enc,0,0,(float)w,(float)h,0,1);
    nvmtl_vk_cmd_set_scissor(&enc,sc->offset.x,sc->offset.y,sc->extent.width,sc->extent.height);
    if(enc.encoding_error)return -1;
    ++clips;
    return 0;
}
static void drain(void){
    while(g_keep_npool){
        pvkDestroyCommandPool(g_dev,g_keep_pool[--g_keep_npool],NULL);
        ++drained;
    }
}
#ifdef X5_EDGE_QUEUE
#include "EdgePlugin.h"
#elif defined(X5_UNIFORM_QUEUE)
#include "UniformPlugin.h"
#endif
int x5_plugin_begin(VkDevice dev,VkQueue queue,uint32_t family,VkCommandBuffer *command,PFN_vkGetDeviceProcAddr gdpa){
    if(!dev || !queue || !command || !gdpa || g_state!=1 || enc.cb || (g_dev && g_dev!=dev))return -1;
    if(g_qfam!=family)drain();
    g_qfam=family;g_dev=dev;g_queue=queue;
#define BIND(name) do { pvk##name=(PFN_vk##name)gdpa(dev,"vk" #name); if(!pvk##name)return -1; } while(0)
    BIND(CmdCopyBufferToImage);BIND(CmdCopyImageToBuffer);
    BIND(CmdDispatch);BIND(CmdBindDescriptorSets);
#ifdef X5_UNIFORM_QUEUE
    BIND(CmdDispatchIndirect);
#endif
    BIND(CmdDraw);BIND(CmdPushConstants);BIND(CmdSetStencilReference);
    BIND(CmdSetStencilWriteMask);BIND(CmdSetDepthWriteEnable);
    BIND(CmdSetViewport);BIND(CmdSetScissor);BIND(CmdBindPipeline);
    BIND(CreateCommandPool);BIND(DestroyCommandPool);BIND(AllocateCommandBuffers);
    BIND(FreeCommandBuffers);BIND(BeginCommandBuffer);
    BIND(QueueBindSparse);BIND(QueueSubmit);BIND(EndCommandBuffer);BIND(CreateFence);BIND(DestroyFence);
    BIND(WaitForFences);BIND(CmdPipelineBarrier);BIND(CmdWriteTimestamp);
    BIND(GetQueryPoolResults);BIND(DestroyQueryPool);
#undef BIND
    reuses+=g_keep_npool!=0;
    if(nvmtl_vk_cmd_begin(NULL,&enc) || !enc.cb || !enc.pool)return -1;
    ++allocated;
    *command=enc.cb;
    return 0;
}
#include "Volume.h"
static unsigned planeCases;
int x5_plugin_planes(VkCommandBuffer cb,VkImage target,VkBuffer storage,unsigned test){
    if(!cb || enc.cb!=cb || !target || !storage || test!=planeCases || test>=X5_PLANE_COUNT)return -1;
    const X5Plane p=x5_plane(test);
    nvk_image i={0};
    i.img=(void *)target;i.w=27;i.h=23;i.fmt=p.format;i.bpp=p.aspect==1?p.bytes:8;
    i.bw=i.bh=p.block;i.mtl_type=p.volume?7:3;i.layers=p.volume?9:4;i.mips=2;i.samples=1;
    nvk_buffer b={0};b.buf=(void *)storage;b.size=X5_PLANE_BUFFER;
    // Metal depth and stencil options are bits 0 and 1. Vulkan uses 1 and 2.
    const uint64_t opt=x5_nv_option(&i,p.aspect>>1,1,2);
    if(opt==UINT64_MAX)return -1;
    const uint64_t saved=x5_nv_swap(opt);
    int rc=0;
    for(unsigned read=0;read<2 && !rc;++read){
        const uint32_t pitch=read?p.dstPitch:p.srcPitch;
        const uint32_t offset=read?X5_DST:X5_SRC;
        const uint32_t step=pitch*(read?p.dstRows:p.srcRows);
        X5Blit q={0,0,p.volume?1:0,13,11,p.volume?3:1,1,0,p.volume?0:1,0,i.layers,
                  offset,pitch,step,b.size,(int)p.volume};
        X5CopyPlan plan={0};
        if(!x5_nv_plan(&i,&b,q,&plan) || plan.spacing!=step){rc=-1;break;}
        for(unsigned z=0;z<3 && !rc;z++){
            const size_t at=offset+z*plan.spacing;
            rc=read?nvmtl_vk_cmd_copy_image_to_buffer_level_layer(&enc,&i,0,0,13,11,&b,at,pitch,1,z+1):
                nvmtl_vk_cmd_copy_buffer_to_image_level_layer(&enc,&b,at,pitch,&i,0,0,13,11,1,z+1);
        }
    }
    if(x5_nv_swap(saved)!=opt || rc || enc.encoding_error || i.layout!=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)return -1;
    ++planeCases;
    return 0;
}
int x5_plugin_planes_close(void){
    drain();
    if(enc.cb || enc.pool || planeCases!=4 || allocated!=4 || retired!=4 || g_cmd_begun!=4 ||
       reuses!=3 || drained!=1 || g_copy_aspect_override || g_copy_bpp_override)return -1;
    fprintf(stderr,"X5 NVMTL plane uploads 12 readbacks 12 pools 1\n");
    return 0;
}
int x5_plugin_close(void){
    fprintf(stderr,"X5 NVMTL clipped %u\n",clips);
    fprintf(stderr,"X5 NVMTL draws %u\n",draws);
    fprintf(stderr,"X5 NVMTL readbacks %u\n",copies);
    fprintf(stderr,"X5 NVMTL transfers %u\n",rounds);
    fprintf(stderr,"X5 NVMTL dispatches %u\n",computes);
    fprintf(stderr,"X5 NVMTL regions %u\n",regionCount);
    if(computes!=3 || clips!=16 || draws!=16 || copies!=32 || rounds!=32)return -1;
    drain();
    if(enc.cb || enc.pool || retired!=35 || allocated!=retired || g_cmd_begun!=retired ||
       (drained!=1 && drained!=2) || allocated-reuses!=drained)return -1;
    fprintf(stderr,"X5 NVMTL pools %u reused %u drained %u\n",allocated,reuses,drained);
    return 0;
}
int x5_plugin_submit(VkQueue queue,VkCommandBuffer command){
    if(!command || enc.cb!=command || !enc.pool || g_queue!=queue || g_state!=1)return -1;
    nvmtl_inflight f;
    X5Commands before=counts();
    if(!x5_commands_follow(latest,before))return -1;
    int result=nvmtl_vk_submit_begin_at(&enc,&f,"X5 graphics fixture");
    if(!result)result=nvmtl_vk_submit_finish(&f);
    latest=counts();
    if(result || !x5_one_submit(before,latest) || latest.submitted!=retired || g_submit_waits!=retired)return -1;
    fprintf(stderr,"X5 NVMTL queue %u\n",retired);
    return 0;
}
#endif
