// SPDX-License-Identifier: MIT
// The descriptor below is a process local stand-in, including failure injection.
#pragma once
namespace lab {
struct Allocator {
    IOAccelPhxNativeClient c;
    explicit Allocator(PhxBringup &g):c(g){c.fenceHandle=0;c.owned=true;}
    IOReturn drop(uint64_t id){
        IOExternalMethodArguments a{};
        a.scalarInput=&id;a.scalarInputCount=1;
        return c.doBoFree(&a);
    }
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
    assert(a.drop(0x100000001ull)==kIOReturnBadArgument && a.c.findOwned(1));
    assert(a.drop(UINT64_MAX)==kIOReturnBadArgument && x5Memory.used==8192);
    assert(a.drop(0)==kIOReturnNotFound && a.drop(PHXN_MAX_BOS)==kIOReturnNotFound);
    assert(!a.drop(1) && a.drop(1)==kIOReturnNotFound && !a.c.gttUsed);
    assert(!x5Memory.used && D::live==live);
    for(unsigned i=0;i<256;i++){
        assert(!a.create(4096,0,4) && a.out[0]==1 && a.out[2]==4 && a.out[3]==3);
        assert(!a.create(4096) && a.out[0]==2);
        assert(!a.drop(1) && !a.c.visUsed && a.c.gttUsed==4096);
        assert(!a.create(1) && a.out[0]==1 && x5Memory.used==8192);
        assert(!a.drop(2) && !a.drop(1) && a.c.liveBos.firstFree()==1);
        assert(!a.c.gttUsed && !x5Memory.used && D::live==live);
    }
    puts("768 Phoenix BO releases and reuses, scalar truncation rejected");
    puts("Phoenix BO allocation: 3 descriptor faults rolled back, 8192 bytes zeroed");
}
}
