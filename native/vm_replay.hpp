// SPDX-License-Identifier: MIT
static void vmTest(PhxBringup &g){
    auto &ctx=g.vm[0];
    assert(ctx.hw==8 && g.hwv[0].ctx==1 && g.hwv[0].binding==1);
    assert(read64(g.ctxRegs,(kRegCtx0BaseLo+16)*4)==(ctx.phys|3));
    IOMemoryDescriptor data;
    for(uint64_t start:{0x1ff000ull,0x3ffff000ull,0x7ffffff000ull,0x800000000000ull}){
        assert(g.vmMap(1,start,&data,8192,4*4096)==kIOReturnSuccess);
        assert(g.ack==257);
        for(unsigned n=0;n<4;n++){
            auto *leaf=g.vmPte(ctx,start+n*4096,false);
            assert(leaf && *leaf==((data.phys+8192+n*4096)|kPteSysFlags));
        }
        assert(!g.vmUnmap(1,start,4*4096));
        for(unsigned n=0;n<4;n++)assert(!*g.vmPte(ctx,start+n*4096,false));
    }
    data.badOffset=4096;
    data.badAddress=(1ull<<48)+4096;
    assert(g.vmMap(1,0x30000,&data,0,8192)==kIOReturnVMError);
    assert(!*g.vmPte(ctx,0x30000,false) && !*g.vmPte(ctx,0x31000,false));
    data.badOffset=UINT64_MAX;
    assert(!g.vmMap(1,0x31000,&data,0,4096));
    auto saved=*g.vmPte(ctx,0x31000,false);
    assert(g.vmMap(1,0x30000,&data,8192,8192)==kIOReturnBusy);
    assert(!*g.vmPte(ctx,0x30000,false) && *g.vmPte(ctx,0x31000,false)==saved);
    assert(!g.vmUnmap(1,0x31000,4096));
    assert(g.vmMap(1,0x7ffffffff000ull,&data,0,8192)==kIOReturnBadArgument);
    assert(g.vmUnmap(1,0x7ffffffff000ull,8192)==kIOReturnBadArgument);
    auto seq=g.gpuRetired();
    assert(g.vmidFree(1,seq) && !g.vmCtx(1));
    assert(g.vmidAlloc()==1 && !g.vmPte(ctx,0x1ff000,false));
    IOBufferMemoryDescriptor::fail=true;
    assert(g.vmidAlloc()==0);
    IOBufferMemoryDescriptor::fail=false;
    auto next=IOBufferMemoryDescriptor::next;
    for(auto pa:{uint64_t(0),uint64_t(17),uint64_t((1ull<<48)-4096)}){
        IOBufferMemoryDescriptor::next=pa;
        assert(g.vmidAlloc()==0 && !g.vm[1].chunk[0]);
    }
    IOBufferMemoryDescriptor::next=next;
    assert(g.vmidAlloc()==2);
    // Occupy all eight VMIDs. Do not evict or free a live binding.
    const uint64_t address=0x30000;
    const uint32_t words=8;
    seq=0;
    for(unsigned h=3;h<=9;h++)assert(g.vmidAlloc()==h);
    for(unsigned h=1;h<=8;h++){
        assert(!g.gpuSubmit(h,true,&address,&words,1,&seq));
        assert(g.vm[h-1].hw==h+7);
    }
    assert(!g.vmidFree(1,0));
    auto latest=seq;
    auto token=g.hwv[0].binding;
    assert(g.gpuSubmit(9,true,&address,&words,1,&seq)==kIOReturnBusy);
    assert(seq==latest && g.gSeq==latest && g.hwv[0].ctx==1 && g.hwv[0].binding==token);
    complete(g,true,latest-7);
    assert(!g.gpuSubmit(9,true,&address,&words,1,&seq));
    assert(!g.vm[0].hw && g.hwv[0].ctx==9 && g.hwv[0].binding==token+1);
    complete(g,true,seq);
    for(unsigned h=1;h<=9;h++)assert(g.vmidFree(h,seq));
    assert(g.vmidAlloc()==1);
    g.dropFlush=true;
    assert(g.gpuSubmit(1,false,&address,&words,1,&seq)==kIOReturnTimeout);
    assert(!g.vmHealthy() && !g.vmidFree(1,0) && g.vmCtx(1));
    assert(g.gpuSubmit(1,false,&address,&words,1,&seq)==kIOReturnNotReady);
    puts("Eight VMIDs, delayed ninth binding and failed invalidation checked");
    puts("Four-level page walk, VMID binding, invalidation and reuse verified");
}
