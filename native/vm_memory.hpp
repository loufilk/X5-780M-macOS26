// SPDX-License-Identifier: MIT
// Physical addresses are names in a synthetic address space only.
using addr64_t=uint64_t;
using IOByteCount=uint64_t;
static constexpr int kIOMemoryMapperNone=0,kernel_task=1,kIODirectionInOut=2,kIOMemoryPhysicallyContiguous=4;
class IOMemoryDescriptor {
public:
    unsigned refs=1;
    uint64_t phys=0x800000000ull,length=0x1000000,badOffset=UINT64_MAX,badAddress=0;
    void retain(){++refs;}
    void release(){assert(refs>1);--refs;}
    uint64_t getLength() const{return length;}
    uint64_t getPhysicalSegment(uint64_t off,uint64_t *size,int mapper){
        assert(mapper==kIOMemoryMapperNone && off<length);
        *size=length-off;return off==badOffset?badAddress:phys+off;
    }
};
class IOBufferMemoryDescriptor {
    std::vector<uint64_t> data;
    uint64_t physical;
public:
    static inline uint64_t next=0x1020000000ull;
    static inline bool fail=false;
    explicit IOBufferMemoryDescriptor(uint64_t length):data(length/8),physical(next){next+=length+4096;}
    static IOBufferMemoryDescriptor *inTaskWithPhysicalMask(int task,int flags,uint32_t bytes,uint64_t mask){
        assert(task==1 && flags==6 && bytes==65536 && mask==0xfffffffff000ull);
        return fail?nullptr:new IOBufferMemoryDescriptor(bytes);
    }
    uint64_t getPhysicalSegment(uint64_t offset,uint64_t *size,int mapper){
        assert(!offset && mapper==kIOMemoryMapperNone);*size=data.size()*8;return physical;
    }
    void *getBytesNoCopy(){return data.data();}
    void release(){delete this;}
};
static inline void flushLine(const volatile void *){}
