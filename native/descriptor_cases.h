// SPDX-License-Identifier: MIT
// Only Vulkan, the address page and counters are substitutes. The actual
// binding/dirty logic, allocation loop and descriptor emission come from the plugin.
#define NVMTL_TABLES_PER_PAGE 256
#define NVMTL_DESC_BATCH_MAX 32
enum {NVMTL_E78_H3,E78C_WRITES,E78C_SETNEW,E78C_SETREUSE};
typedef struct {nvk_buffer buffer;} nvmtl_address_page;
static VkDevice g_dev;
static VkDescriptorSetLayout g_setLayout;
static pthread_mutex_t g_desc_lock=PTHREAD_MUTEX_INITIALIZER;
#define NVMTL_MAX_POOLS 64
#define NVMTL_MAX_SETS 4096
static unsigned g_ndescPools=1;
static _Atomic int g_state=1;
static int g_mutable_layout=1;
static int poolHandle;
static VkDescriptorPool g_descPools[NVMTL_MAX_POOLS]={(VkDescriptorPool)&poolHandle};
static int g_mutable=1,g_mutable_stex=1;
static nvk_buffer g_dummyBuf;
static nvk_image g_dummyImg,g_dummyStex;
static VkBufferView g_dummyTexView;
static VkSampler g_dummySampler;
static int nvmtl_table_ubo(void){return 1;}
static int nvmtl_address_snapshot(nvk_cmdbuf *c,uint32_t which,VkDescriptorBufferInfo *ai){
    assert(c && which<2 && ai);
    *ai=(VkDescriptorBufferInfo){(VkBuffer)c,0,64};
    return 0;
}
static unsigned requested=1,attempts,opens,mode;
static unsigned nvmtl_desc_batch(void){return requested;}
static VkResult pvkCreateDescriptorPool(VkDevice dev,const VkDescriptorPoolCreateInfo *ci,
        const VkAllocationCallbacks *a,VkDescriptorPool *out){
    assert(dev==g_dev && ci && ci->maxSets==512 && !a && out);++opens;
    if(mode==7)return VK_ERROR_DEVICE_LOST;
    if(mode==8)return VK_SUCCESS;
    *out=(VkDescriptorPool)&opens;
    return VK_SUCCESS;
}
static int ensure_descriptors_locked(void){return 0;}
static int nvmtl_enc78_on(int i){return i==NVMTL_E78_H3;}
static int nvmtl_dirty_only_on(void){return 1;}
static void nvmtl_enc78_count(int i,unsigned n){(void)i;(void)n;}
static int handles[2048];
static unsigned issued,updated,nwrites,ncopies,images[128];
static void *views[128];
static VkResult pvkAllocateDescriptorSets(VkDevice dev,const VkDescriptorSetAllocateInfo *a,VkDescriptorSet *out){
    assert(dev==g_dev && a && a->descriptorSetCount && a->descriptorSetCount<=32 && issued+32<2048 && out);
    ++attempts;
    if(mode==1)return VK_ERROR_OUT_OF_HOST_MEMORY;
    if(mode==2)return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    if(mode==3)return VK_ERROR_DEVICE_LOST;
    if(mode==4 && a->descriptorSetCount>1)return VK_ERROR_FRAGMENTED_POOL;
    if(mode>=5 && a->descriptorPool==g_descPools[0])return VK_ERROR_OUT_OF_POOL_MEMORY;
    if(mode==6 && a->descriptorSetCount>1)return VK_ERROR_FRAGMENTED_POOL;
    for(uint32_t i=0;i<a->descriptorSetCount;i++)out[i]=(VkDescriptorSet)&handles[issued++];
    return VK_SUCCESS;
}
static VkResult pvkFreeDescriptorSets(VkDevice dev,VkDescriptorPool pool,uint32_t n,const VkDescriptorSet *p){
    (void)dev;(void)pool;(void)n;(void)p;
    return VK_SUCCESS;
}
static void pvkUpdateDescriptorSets(VkDevice dev,uint32_t nw,const VkWriteDescriptorSet *w,
                                    uint32_t nc,const VkCopyDescriptorSet *cp){
    assert(dev==g_dev && nw+nc<=NVMTL_NBIND);
    ++updated;nwrites=nw;ncopies=nc;
    memset(images,0,sizeof images);
    for(unsigned i=0;i<nw;i++){
        assert(w[i].descriptorCount==1 && w[i].dstSet==(VkDescriptorSet)&handles[issued-1]);
        if(w[i].descriptorType==VK_DESCRIPTOR_TYPE_STORAGE_IMAGE){
            unsigned k=w[i].dstBinding-NVMTL_STEX_BINDING_NUMBER;
            assert(k<128 && w[i].pImageInfo && !images[k]++);
            views[k]=(void *)w[i].pImageInfo->imageView;
        }
    }
    for(unsigned i=0;i<nc;i++){
        unsigned k=cp[i].dstBinding-NVMTL_STEX_BINDING_NUMBER;
        assert(k<128 && cp[i].srcBinding==cp[i].dstBinding && !images[k]++);
        assert(cp[i].srcSet && cp[i].srcSet!=cp[i].dstSet);
    }
}
static unsigned allocCount,blockAlloc;
static void *fixture_alloc(size_t bytes){
    allocCount++;
    return blockAlloc?NULL:malloc(bytes);
}
#define malloc fixture_alloc
#include "Stages.inc"
#undef malloc
static void texture_cases(void){
    nvk_cmdbuf bad={0};nvk_pipeline any={0};
    blockAlloc=1;
    assert(!nvmtl_snapshot_set_c(&bad,0,&any));
    assert(!issued && !updated && !bad.x5Descriptors && bad.skipped && bad.encoding_error);
    blockAlloc=0;
    for(unsigned set=0;set<2;++set){
        nvk_cmdbuf c={0};nvk_pipeline p={0};p.bmask_ok=1;
        int expected[256];
        for(unsigned i=0;i<128;i++)assert(!nvmtl_vk_bind_storage_view(&c,set,i,&expected[i]));
        for(unsigned i=0;i<128;i++){
            p.stex_hi[set]=i+1;
            VkDescriptorSet fresh=nvmtl_snapshot_set_c(&c,set,&p);
            assert(fresh && nwrites==1 && ncopies==i && views[i]==&expected[i]);
            for(unsigned j=0;j<=i;j++)assert(images[j]==1);
            assert(nvmtl_snapshot_set_c(&c,set,&p)==fresh);
        }
        for(unsigned i=0;i<128;i++){
            VkDescriptorSet old=nvmtl_snapshot_set_c(&c,set,&p);
            assert(!nvmtl_vk_bind_storage_view(&c,set,i,&expected[128+i]));
            VkDescriptorSet fresh=nvmtl_snapshot_set_c(&c,set,&p);
            assert(fresh && fresh!=old && views[i]==&expected[128+i]);
            assert(nwrites==1 && ncopies==127);
            for(unsigned j=0;j<128;j++)assert(images[j]==1 && views[j]==&expected[j+(j<=i?128:0)]);
            assert(nvmtl_snapshot_set_c(&c,set,&p)==fresh);
        }
        assert(!c.encoding_error && !c.skipped && c.nsets==256);
        assert(!nvmtl_snapshot_set_c(&c,2,&p) && c.encoding_error);
        p.stex_hi[set]=129;c.encoding_error=0;
        assert(!nvmtl_snapshot_set_c(&c,set,&p) && c.encoding_error);
        assert(!nvmtl_vk_bind_texel_view(&c,set,127,&c,1));
        assert(nvmtl_vk_bind_texel_view(&c,set,128,&c,1));
        assert(c.x5Descriptors && allocCount==2+set);
        free(c.x5Descriptors);free(c.sets);free(c.table);
    }
    assert(issued==512 && updated==512);
    for(unsigned k=0;k<5;k++){
        nvk_cmdbuf c={0};nvk_pipeline p={0};
        assert(!nvmtl_vk_bind_storage_view(&c,0,0,NULL));
        p.stex_hi[0]=k==0 || k>=3;
        p.bmask_ok=1;
        p.tbany=k!=0;
        if(k>0 && k<3){p.tbm[0][0]=1;p.bmask[0]=UINT64_C(1)<<NVMTL_NBUF;}
        if(k>=3)p.tbm[0][2]=1;
        g_mutable=k!=1;g_mutable_stex=k!=3;
        assert(!nvmtl_snapshot_set_c(&c,0,&p) && c.encoding_error && updated==512);
        free(c.x5Descriptors);free(c.sets);free(c.table);
    }
    g_mutable=g_mutable_stex=1;
    puts("256 single-view updates, 32512 retained copies, five missing storage or texel inputs refused");
    puts("Two descriptor workspaces for 512 updates, one allocation refusal");
    puts("512 storage descriptor updates and 512 immediate reuses");
}

static void pool_cases(void){
    requested=32;
    for(mode=1;mode<=8;mode++){
        attempts=opens=0;g_state=1;g_ndescPools=1;
        nvk_cmdbuf c={0};nvk_pipeline p={0};p.bmask_ok=1;
        assert(!nvmtl_vk_bind_storage_view(&c,0,0,NULL));
        VkDescriptorSet got=nvmtl_snapshot_set_c(&c,0,&p);
        assert(!!got==(mode>=4 && mode<=6));
        const unsigned calls[]={0,1,1,1,2,3,4,2,2};
        assert(attempts==calls[mode] && opens==(mode>=5));
        assert((g_state<0)==(mode==3 || mode==7));
        assert(g_ndescPools==1+(unsigned)(mode==5 || mode==6));
        assert(c.ndcache==(mode==5?31u:0u));
        if(g_state<0)assert(!nvmtl_snapshot_set_c(&c,0,&p) && attempts==calls[mode]);
        free(c.x5Descriptors);free(c.sets);free(c.table);
    }
    mode=0;g_state=1;g_ndescPools=1;requested=1;
    puts("Eight pool paths, single-slot reuse and no retry on terminal errors");
}
