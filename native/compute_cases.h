// SPDX-License-Identifier: MIT
// Capture dispatches at the Vulkan boundary. Verify the 3D regions independently.
static uint32_t grid[3],group[3],pc[12],count,binds,pushes,seen[19][19][19];
static int wide;
static VKAPI_ATTR void VKAPI_CALL test_bind(VkCommandBuffer c,VkPipelineBindPoint bp,VkPipeline pipe){
    assert(c && bp==VK_PIPELINE_BIND_POINT_COMPUTE && pipe);++binds;
    memcpy(variant,(const void *)pipe,sizeof variant);
}
static VKAPI_ATTR void VKAPI_CALL test_sets(VkCommandBuffer c,VkPipelineBindPoint bp,VkPipelineLayout p,
         uint32_t first,uint32_t n,const VkDescriptorSet *s,uint32_t dynamic,const uint32_t *offsets){
    (void)offsets;
    assert(c && bp==VK_PIPELINE_BIND_POINT_COMPUTE && p && !first && n==2 && !dynamic);
    assert(s[0]==snapshots[0] && s[1]==snapshots[1] && binds==1);
}
static VKAPI_ATTR void VKAPI_CALL test_push(VkCommandBuffer c,VkPipelineLayout p,VkShaderStageFlags stage,
                            uint32_t off,uint32_t size,const void *data){
    assert(c && p && stage==VK_SHADER_STAGE_COMPUTE_BIT && !off && size==sizeof pc && data);
    assert(pushes==count);
    memcpy(pc,data,size);++pushes;
}
static VKAPI_ATTR void VKAPI_CALL test_dispatch(VkCommandBuffer c,uint32_t x,uint32_t y,uint32_t z){
    assert(c && binds && pushes==count+1);
    const uint32_t n[]={x,y,z};
    uint64_t end[3];
    uint32_t packed[16];
    assert(x5_air_part(pc,group,variant,n,packed));
    for(unsigned i=0;i<3;i++){
        assert(packed[i]==pc[6+i] && packed[4+i]==grid[i]);
        assert(1+((packed[3]>>(10*i))&1023)==group[i]);
    }
    for(unsigned i=7;i<16;i++)assert(!packed[i]);
    for(int d=0;d<3;d++){
        assert(pc[d]==grid[d] && pc[9+d]==((uint64_t)grid[d]+group[d]-1)/group[d]);
        assert(pc[d+3]==(uint64_t)pc[d+6]*group[d]);
        assert(n[d] && n[d]<=g_lim.maxComputeWorkGroupCount[d]);
        end[d]=pc[3+d]+(uint64_t)n[d]*variant[d];
        assert(end[d]<=grid[d]);
        if(variant[d]!=group[d])assert(n[d]==1 && variant[d]==grid[d]%group[d] && end[d]==grid[d]);
    }
    if(!wide){
        for(uint32_t k=pc[5];k<end[2];k++)
        for(uint32_t j=pc[4];j<end[1];j++)
        for(uint32_t i=pc[3];i<end[0];i++)assert(!seen[k][j][i]++);
    }else{
        uint64_t split=group[0]==2 && count==1 ? UINT32_MAX-1u : UINT32_MAX;
        assert(pc[3]==(count==2?UINT32_MAX-1u:count?0x80000000u:0u));
        assert(end[0]==(count?split:0x80000000u));
    }
    ++count;
}
static void region_cases(void){
    uint32_t words[16];
    for(uint32_t n=1;n<=1024;n++){
        uint32_t local[3]={n,1,1},src[12]={8*n,2,1,5*n,1,0,5,1,0,8,2,1};
        assert(x5_air_region(src,local,words));
        const uint32_t expected[16]={5,1,0,n-1,8*n,2,1};
        assert(!memcmp(expected,words,sizeof words));
        for(int i=0;i<12;i++){
            src[i]^=0x80000000u;
            assert(!x5_air_region(src,local,words));
            assert(!memcmp(expected,words,sizeof words));
            src[i]^=0x80000000u;
        }
    }
    const uint32_t grid[12]={8192,1,1,0,0,0,0,0,0,64,1,1},local[3]={128,1,1};
    const uint32_t expected[16]={0,0,0,127,8192,1,1};
    assert(x5_air_region(grid,local,words) && !memcmp(expected,words,sizeof words));
    puts("1025 AIR regions, 12288 rejected field mutations");
}
static void group_limits(void){
    const uint32_t dims[]={0,1,2,3,8,32,64,128,129,512,1024,1025,1u<<21,1u<<22,UINT32_MAX};
    const uint32_t grid[]={1,1,1};
    int before=g_state;
    for(int state=-1;state<=1;state++){
        g_state=state;
        g_lim.maxComputeWorkGroupInvocations=1024;
        for(int i=0;i<3;i++)g_lim.maxComputeWorkGroupSize[i]=1024;
        assert(nvmtl_vk_tg_reject(grid,grid,0,0)==(state!=1));
    }
    unsigned cases=0;
    for(unsigned i=0;i<2;i++){
        const uint32_t cap[]={i?1024:512,1024,128};
        g_lim.maxComputeWorkGroupInvocations=1024;
        memcpy(g_lim.maxComputeWorkGroupSize,cap,sizeof cap);
        for(unsigned x=0;x<15;x++)
        for(unsigned y=0;y<15;y++)
        for(unsigned z=0;z<15;z++)
        for(unsigned flat=0;flat<2;flat++){
            uint32_t l[]={dims[x],dims[y],dims[z]};
            // Independent predicate, bounded before multiplying.
            int possible=l[0] && l[1] && l[2] && l[0]<=1024 && l[1]<=1024 && l[2]<=1024;
            int normal=l[0]<=cap[0] && l[1]<=cap[1] && l[2]<=cap[2];
            int ok=possible && l[0]*l[1]*l[2]<=1024 && (normal || (flat && l[0]*l[1]*l[2]<=cap[0]));
            assert(nvmtl_vk_tg_reject(l,grid,0,flat)==!ok);
            assert(nvmtl_vk_tg_reject(l,0,"indirect",flat)==!ok);
            cases+=2;
        }
    }
    g_state=before;
    assert(cases==27000);
    puts("27000 threadgroup shape checks including 96-bit products");
}
static void compute_cases(void){
    group_limits();
    region_cases();
    uint32_t args[21]={13,15,10,12,12,8,3,2,1,4,3,2,4,6,8,1,3,2,1,1,1};
    uint32_t result[16],saved[16];
    assert(x5_air_part(args,args+12,args+15,args+18,result));
    memcpy(saved,result,sizeof result);
    for(unsigned i=0;i<21;i++){
        args[i]^=0x40000000u;
        assert(!x5_air_part(args,args+12,args+15,args+18,result));
        assert(!memcmp(result,saved,sizeof saved));
        args[i]^=0x40000000u;
    }
    uint32_t exact[21]={1024,2,1,0,0,0,0,0,0,1,1,1,1024,2,1,1024,2,1,1,1,1};
    assert(!x5_air_part(exact,exact+12,exact+15,exact+18,result));
    puts("AIR edge regions validated, 21 field mutations and oversized group refused");
    pvkCmdBindPipeline=test_bind;pvkCmdBindDescriptorSets=test_sets;
    pvkCmdPushConstants=test_push;pvkCmdDispatch=test_dispatch;
    nvk_cmdbuf cb={0};cb.cb=(VkCommandBuffer)&cb;
    nvk_pipeline pipe={0};pipe.layout=&pipe;pipe.pipe=&cb;
    snapshots[0]=(VkDescriptorSet)&pipe;snapshots[1]=(VkDescriptorSet)&cb;
    unsigned total=0;
    for(unsigned n=0;n<1024;n++){
        for(int d=0;d<3;d++){
            grid[d]=1+((n*(d*6+5)+d*7)%19);
            group[d]=1+((n/(1u<<(3*d)))%7);
            g_lim.maxComputeWorkGroupCount[d]=1+((n+2*d)%5);
        }
        shapeIndex=count=binds=pushes=0;
        memset(seen,0,sizeof seen);
        nvmtl_vk_cmd_dispatch_threads(&cb,&pipe,grid,group);
        assert(count && count==pushes && !cb.skipped && !cb.nobind && !cb.encoding_error);
        for(uint32_t k=0;k<grid[2];k++)
        for(uint32_t j=0;j<grid[1];j++)
        for(uint32_t i=0;i<grid[0];i++)assert(seen[k][j][i]==1);
        total+=count;
    }
    for(unsigned d=0;d<3;++d){grid[d]=7;group[d]=3;}
    for(failAt=1;failAt<=8;failAt++){
        nvk_cmdbuf bad={0};bad.cb=(VkCommandBuffer)&bad;
        snapshotCount=shapeIndex=count=binds=pushes=0;
        nvmtl_vk_cmd_dispatch_threads(&bad,&pipe,grid,group);
        assert(shapeIndex==failAt && !snapshotCount && !count && !binds && !pushes);
        assert(bad.skipped==1 && bad.encoding_error);
    }
    failAt=0;
    puts("Eight partial pipeline failures stopped before descriptor allocation");
    wide=1;
    for(int d=0;d<3;d++){grid[d]=group[d]=1;g_lim.maxComputeWorkGroupCount[d]=0x80000000u;}
    grid[0]=UINT32_MAX;
    for(unsigned local=1;local<=2;++local){
        if(local==2)g_lim.maxComputeWorkGroupCount[0]=0x40000000u;
        group[0]=local;shapeIndex=count=binds=pushes=0;
        nvmtl_vk_cmd_dispatch_threads(&cb,&pipe,grid,group);
        assert(count==(local==1?2u:3u));
    }
    for(unsigned d=0;d<2;d++){
        VkDescriptorSet prev=snapshots[d];snapshots[d]=VK_NULL_HANDLE;
        shapeIndex=count=binds=pushes=0;cb.encoding_error=cb.nobind=0;
        nvmtl_vk_cmd_dispatch_threads(&cb,&pipe,grid,group);
        assert(!count && !binds && !pushes && cb.encoding_error && cb.nobind);
        snapshots[d]=prev;
    }
    printf("1024 compute grids, %u chunks, 2 wide grids, 2 descriptor errors\n",total);
}
