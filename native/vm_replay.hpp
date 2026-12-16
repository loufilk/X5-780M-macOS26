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
    auto seq=g.gpuRetired();
    assert(g.vmidFree(1,seq) && !g.vmCtx(1));
    assert(g.vmidAlloc()==1 && !g.vmPte(ctx,0x1ff000,false));
    IOBufferMemoryDescriptor::fail=true;
    assert(g.vmidAlloc()==0);
    IOBufferMemoryDescriptor::fail=false;
    assert(g.vmidAlloc()==2);
    puts("Four-level page walk, VMID binding, invalidation and reuse verified");
}
