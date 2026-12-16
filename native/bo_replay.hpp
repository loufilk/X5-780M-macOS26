// SPDX-License-Identifier: MIT
// The descriptor below is a process local stand-in, including failure injection.
#pragma once
namespace lab {
struct Allocator {
    IOAccelPhxNativeClient c;
    explicit Allocator(PhxBringup &g):c(g){c.fenceHandle=0;c.owned=true;}
    IOReturn pin(uint64_t address,uint64_t size,uint64_t flags=0,uint64_t gpu=0){
        const uint64_t in[]={address,size,flags,gpu};
        IOExternalMethodArguments a{};
        a.scalarInputCount=a.scalarOutputCount=4;a.scalarInput=in;a.scalarOutput=out;
        return c.doBoImportHost(&a);
    }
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
    using H=IOMemoryDescriptor;
    constexpr uint64_t va=0x240000000ull;
    assert(a.pin(va,0)==kIOReturnBadArgument && a.pin(va,4097)==kIOReturnBadArgument);
    assert(a.pin(va+1,4096)==kIOReturnBadArgument && a.pin(0,4096)==kIOReturnBadArgument);
    assert(a.pin(va,4096,1)==kIOReturnBadArgument && a.pin(va,4096,0,va)==kIOReturnBadArgument);
    assert(a.pin(UINT64_MAX-4095,8192)==kIOReturnBadArgument);
    assert(a.pin(va,kHostMaxBo+4096)==kIOReturnNoMemory);
    for(unsigned i=1;i<=3;i++){
        H::hostFault=i;
        assert(a.pin(va,8192)==(i==3?kIOReturnVMError:kIOReturnNoMemory));
        assert(!H::imported && !x5Memory.used && !a.c.hostUsed && !a.c.findOwned(1));
        H::hostFault=0;
    }
    assert(x5Memory.reserve(x5::Memory::cap-4096));
    assert(a.pin(va,8192)==kIOReturnNoMemory && a.create(8192)==kIOReturnNoMemory);
    assert(x5Memory.release(x5::Memory::cap-4096));
    for(unsigned i=0;i<128;i++){
        assert(!a.pin(va,8192) && a.out[0]==1 && a.out[1]==8192 && !a.out[2] && !a.out[3]);
        auto *b=a.c.findOwned(1);
        assert(b && !b->kva && b->host && b->md->pinned && a.c.hostUsed==8192 && H::imported==1);
        assert(!a.create(4096) && x5Memory.used==12288);
        assert(!a.drop(1) && !H::imported && !a.c.hostUsed && x5Memory.used==4096);
        assert(!a.drop(2) && !x5Memory.used && H::prepared==H::completed && H::completed==i+1);
    }
    puts("128 matched host prepares and completions, no descriptor or budget leak");
    assert(!a.create(4096) && !a.pin(va,4096));
    auto *b=a.c.findOwned(1);
    auto query=[&](uint32_t id,IOReturn expected){
        IOOptionBits options=17;
        IOMemoryDescriptor *md=&a.c.mem;
        assert(a.c.clientMemoryForType(id,&options,&md)==expected);
        assert(!options && !a.c.mutex.held && !g.lifecycle.held);
        if(expected==kIOReturnSuccess){
            assert(md==b->md && md->refs==2);
            md->release();
        }else assert(!md);
        assert(b->md->refs==1);
    };
    query(1,kIOReturnSuccess);query(2,kIOReturnUnsupported);query(3,kIOReturnNotFound);
    a.c.closing=true;query(1,kIOReturnNotOpen);a.c.closing=false;
    a.c.hello=false;query(1,kIOReturnNotReady);a.c.hello=true;
    ++a.c.x5Opened;query(1,kIOReturnNotReady);--a.c.x5Opened;
    g.isSleeping=true;query(1,kIOReturnNotReady);g.isSleeping=false;
    g.stopped=true;query(1,kIOReturnNotReady);g.stopped=false;
    g.vmFaulted=true;query(1,kIOReturnNotReady);g.vmFaulted=false;
    g.lifecycleLock=nullptr;query(1,kIOReturnNotReady);g.lifecycleLock=&g.lifecycle;
    --b->md->length;query(1,kIOReturnNotReady);++b->md->length;
    auto *bytes=b->kva;b->kva=nullptr;query(1,kIOReturnNotReady);b->kva=bytes;
    query(1,kIOReturnSuccess);
    assert(!a.drop(1) && !a.drop(2) && !x5Memory.used && !H::imported);
    puts("13 descriptor lookups across lifecycle states and invalid views");
    puts("768 Phoenix BO releases and reuses, scalar truncation rejected");
    puts("Phoenix BO allocation: 3 descriptor faults rolled back, 8192 bytes zeroed");
}
}
