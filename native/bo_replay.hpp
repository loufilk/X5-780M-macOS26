// SPDX-License-Identifier: MIT
// The descriptor below is a process local stand-in, including failure injection.
#pragma once
namespace lab {
struct Allocator {
    IOAccelPhxNativeClient c;
    explicit Allocator(PhxBringup &g):c(g){c.fenceHandle=0;}
    uint64_t out[4]{};
    IOReturn create(uint64_t bytes,uint64_t alignment=4096,uint64_t domain=2,uint64_t flags=0){
        phxn_gem_create_in in{bytes,alignment,domain,flags};
        IOExternalMethodArguments a{};
        a.structureInput=&in;a.structureInputSize=sizeof(in);
        a.scalarOutput=out;a.scalarOutputCount=4;
        return c.doBoCreate(&a);
    }
};
static void allocations(PhxBringup &g){
    using D=IOBufferMemoryDescriptor;
    const unsigned live=D::live;
    Allocator a(g);
    for(unsigned i=1;i<=3;i++){
        D::fault=i;
        assert(a.create(4097)==kIOReturnNoMemory);
        assert(D::live==live && !x5Memory.used && !a.c.gttUsed && a.c.liveBos.firstFree()==1 && !a.out[0]);
        D::fault=0;
    }
    assert(a.create(0)==kIOReturnBadArgument && a.create(UINT64_MAX)==kIOReturnBadArgument);
    assert(a.create(4096,8193)==kIOReturnBadArgument && a.create(4096,1<<22)==kIOReturnBadArgument);
    assert(a.create(4096,0,1)==kIOReturnUnsupported && a.create(kGttMaxBo+1)==kIOReturnNoMemory);
    assert(!a.create(4097,1u<<21));
    assert(a.out[0]==1 && a.out[1]==8192 && a.out[2]==2 && a.out[3]==PHXN_PLACED_ZEROED);
    assert(a.c.gttUsed==8192 && x5Memory.used==8192 && a.c.liveBos.firstFree()==2);
    for(unsigned i=0;i<8192;i++)assert(!a.c.bos[1].kva[i]);
    a.c.boRelease(a.c.bos[1]);
    assert(!x5Memory.used && D::live==live);
    puts("Phoenix BO allocation: 3 descriptor faults rolled back, 8192 bytes zeroed");
}
}
