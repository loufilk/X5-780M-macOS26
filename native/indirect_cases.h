// SPDX-License-Identifier: MIT
// Test both C encoders with no mapped argument storage. The GPU supplies dimensions.
static VkDeviceSize plannedOffset;
static VkBuffer plannedBuffer;
static VKAPI_ATTR void VKAPI_CALL indirect_check(VkCommandBuffer cb,VkBuffer b,VkDeviceSize off){
    assert(cb && b==plannedBuffer && off==plannedOffset && !count && binds==1);
    if(pushes){
        assert(pushes==1);
        for(unsigned d=0;d<3;d++){
            assert(pc[d]==(0x80000000u|group[d]) && pc[9+d]==0x80000000u);
            assert(!pc[3+d] && !pc[6+d] && variant[d]==group[d]);
        }
    }
    count++;
}
static void indirect_cases(void){
    int saved=g_state;
    VkPhysicalDeviceLimits limits=g_lim;
    g_state=1;
    for(unsigned i=0;i<3;i++){group[i]=1u<<(3-i);g_lim.maxComputeWorkGroupSize[i]=64;}
    g_lim.maxComputeWorkGroupInvocations=256;
    pvkCmdDispatchIndirect=indirect_check;
    uint32_t rawShape[3]={8,4,2};
    nvk_buffer buf={0};buf.buf=&buf;plannedBuffer=(VkBuffer)&buf;
    nvk_pipeline p={0};p.pipe=rawShape;p.layout=&p;
    snapshots[0]=(VkDescriptorSet)&p;snapshots[1]=(VkDescriptorSet)&buf;
    unsigned issued=0,refused=0;
    for(unsigned typed=0;typed<2;typed++){
        for(unsigned a=0;a<68;++a)for(unsigned b=0;b<69;++b){
            nvk_cmdbuf c={0};c.cb=(VkCommandBuffer)&c;
            buf.size=a<64?a:SIZE_MAX-(67-a);
            plannedOffset=b<64?b:SIZE_MAX-(68-b);
            count=binds=pushes=shapeIndex=snapshotCount=0;
            if(typed)nvmtl_vk_cmd_dispatch_indirect_tg(&c,&p,&buf,plannedOffset,group);
            else nvmtl_vk_cmd_dispatch_indirect(&c,&p,&buf,plannedOffset);
            int good=!(plannedOffset%4) && buf.size>=12 && plannedOffset<=buf.size-12;
            assert(count==(unsigned)good && binds==count && pushes==typed*count);
            assert((!c.encoding_error)==good && c.skipped==(unsigned)!good);
            assert(shapeIndex==typed*count && snapshotCount==typed*count*2);
            if(good)issued++;else refused++;
        }
    }
    buf.size=12;plannedOffset=0;
    for(unsigned mode=0;mode<16;mode++){
        nvk_cmdbuf c={0};c.cb=(VkCommandBuffer)&c;
        nvk_buffer b=buf;
        nvk_pipeline pipe=p;
        uint32_t local[3]={8,4,2};
        count=binds=pushes=shapeIndex=snapshotCount=0;
        if(mode==0)b.buf=NULL;
        if(mode==1)c.cb=NULL;
        if(mode==2)pipe.ag_req=8;
        if(mode==3)pipe.layout=NULL;
        if(mode==4)failAt=1;
        if(mode==5)local[2]=0;
        if(mode==6)local[0]=65;
        if(mode==7)local[2]=9;
        if(mode==8)snapshots[0]=VK_NULL_HANDLE;
        if(mode==9)snapshots[1]=VK_NULL_HANDLE;
        if(mode==10)g_state=-1;
        if(mode>=14){
            if(mode==14)pipe.pipe=NULL;else c.nobind=1;
            nvmtl_vk_cmd_dispatch_indirect(&c,&pipe,&b,0);
        }else nvmtl_vk_cmd_dispatch_indirect_tg(&c,mode==11?NULL:&pipe,mode==12?NULL:&b,0,mode==13?NULL:local);
        assert(!count && !binds && !pushes && c.encoding_error);
        assert((mode==4 || mode==8 || mode==9) || (!shapeIndex && !snapshotCount));
        failAt=0;g_state=1;
        snapshots[0]=(VkDescriptorSet)&p;snapshots[1]=(VkDescriptorSet)&buf;
        nvmtl_vk_cmd_dispatch_indirect_tg(&c,&p,&buf,0,group);
        nvmtl_vk_cmd_dispatch_indirect(&c,&p,&buf,0);
        assert(!count && !binds && !pushes);
    }
    assert(issued+refused==9384);
    g_lim=limits;g_state=saved;pvkCmdDispatchIndirect=NULL;
    snapshots[0]=snapshots[1]=VK_NULL_HANDLE;
    printf("9384 indirect argument layouts, %u issued, %u refused and 16 encoding errors\n",issued,refused);
}
