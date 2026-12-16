// SPDX-License-Identifier: MIT
// Physical addresses are names in a synthetic address space only.
using addr64_t=uint64_t;
using IOByteCount=uint64_t;
static constexpr int kIOMemoryMapperNone=0,kernel_task=1,kIODirectionInOut=2,kIOMemoryPhysicallyContiguous=4;
#ifndef PAGE_SIZE
#define PAGE_SIZE 4096
#endif
static constexpr int kIOMemoryKernelUserShared=8;
class IOMemoryDescriptor {
public:
    unsigned refs=1;
    bool heap=false;
    static inline unsigned hostFault=0, imported=0, prepared=0, completed=0;
    bool host=false, pinned=false;
    virtual ~IOMemoryDescriptor(){
        if(host){assert(!pinned && imported);--imported;}
    }
    static IOMemoryDescriptor *withAddressRange(uint64_t va,uint64_t size,int direction,int task){
        assert(va && size && task==2 && direction==kIODirectionInOut);
        if(hostFault==1)return nullptr;
        auto *md=new IOMemoryDescriptor;
        md->heap=md->host=true;
        md->length=size-(hostFault==2?4096:0);
        ++imported;
        return md;
    }
    IOReturn prepare(){
        assert(host && !pinned);
        if(hostFault==3)return kIOReturnVMError;
        pinned=true;++prepared;
        return kIOReturnSuccess;
    }
    void complete(){assert(host && pinned);pinned=false;++completed;}
    uint64_t phys=0x800000000ull,length=0x1000000,badOffset=UINT64_MAX,badAddress=0;
    void retain(){++refs;}
    void release(){
        assert(refs>1 || (refs==1 && heap));
        if(!--refs)delete this;
    }
    uint64_t getLength() const{return length;}
    uint64_t getPhysicalSegment(uint64_t off,uint64_t *size,int mapper){
        assert(mapper==kIOMemoryMapperNone && off<length);
        *size=length-off;return off==badOffset?badAddress:phys+off;
    }
};
class IOBufferMemoryDescriptor : public IOMemoryDescriptor {
    std::vector<uint64_t> data;
    uint64_t physical;
public:
    static inline uint64_t next=0x1020000000ull;
    static inline bool fail=false;
    static inline unsigned fault=0,live=0;
    static inline void *external=nullptr;
    void *backing=nullptr;
    static IOBufferMemoryDescriptor *inTaskWithOptions(int task,int flags,uint64_t n,uint64_t alignment){
        assert(task==1 && flags==10 && alignment==4096 && n && !(n&4095) && n<=65536);
        if(fault==1)return nullptr;
        auto *result=new IOBufferMemoryDescriptor(n);
        result->heap=true;result->length=n-(fault==2?4096:0);
        result->backing=external;
        return result;
    }
    ~IOBufferMemoryDescriptor() override{assert(live);--live;}
    explicit IOBufferMemoryDescriptor(uint64_t length):data(length/8,UINT64_MAX),physical(next){++live;next+=length+4096;}
    static IOBufferMemoryDescriptor *inTaskWithPhysicalMask(int task,int flags,uint32_t bytes,uint64_t mask){
        assert(task==1 && flags==6 && bytes==65536 && mask==0xfffffffff000ull);
        return fail?nullptr:new IOBufferMemoryDescriptor(bytes);
    }
    uint64_t getPhysicalSegment(uint64_t offset,uint64_t *size,int mapper){
        assert(!offset && mapper==kIOMemoryMapperNone);*size=data.size()*8;return physical;
    }
    void *getBytesNoCopy(){return fault==3?nullptr:backing?backing:data.data();}
    void release(){if(heap)IOMemoryDescriptor::release();else delete this;}
};
static inline void flushLine(const volatile void *){}
