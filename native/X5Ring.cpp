// Headless diagnostic for an already initialized, paired development service.
// No service loading, arbitrary packets, custom addresses, or register writes.
#include "Device.hpp"
#include "RingDirect.hpp"
#include <stdio.h>
#include <unistd.h>
namespace x5ring {
struct Darwin : x5client::Device {
    bool connect(){return Device::connect(X5_QUEUES);}
    bool matches(const uint64_t *v)const{
        return initial.service==v[X5_B_SERVICE] && initial.parent==v[X5_B_PARENT] &&
               initial.cu==v[X5_B_CU] && initial.rb==v[X5_B_RB];
    }
    uint32_t exchange(uint32_t op,const uint64_t *in,uint32_t n,const void *data,size_t bytes,
                      uint64_t *out,uint32_t &count,void *dest,size_t *size){
        return IOConnectCallMethod(port,op,in,n,data,bytes,out,&count,dest,size);
    }
    uint32_t map(uint32_t handle,uint64_t &addr,uint64_t &size){
        return IOConnectMapMemory64(port,handle,mach_task_self(),&addr,&size,kIOMapAnywhere);
    }
    uint32_t unmap(uint32_t handle,uint64_t addr){
        return IOConnectUnmapMemory64(port,handle,mach_task_self(),addr);
    }
};
}
int main(int argc,const char **argv){
    if(argc!=3 || strcmp(argv[2],"--acknowledge-device-writes") || geteuid()!=0)return 2;
    const unsigned rounds=!strcmp(argv[1],"--fixed-x5")?2:!strcmp(argv[1],"--repeat-x5")?65:0;
    if(!rounds)return 2;
    x5ring::Darwin port;
    x5ring::Direct driver(port);
    const bool ok=driver.run(rounds) && port.finish(X5_QUEUES);
    const auto &s=driver.trace;
    printf("{\"mode\":\"direct-ib\",\"service\":%llu,\"parent\":%llu,\"cu\":%llu,\"rb\":%llu,\"ok\":%s,\"epoch\":%llu,\"first\":%llu,\"last\":%llu,"
           "\"graphics\":%u,\"compute\":%u,\"submits\":%u,\"waits\":%u,\"passed\":%u,"
           "\"words\":%u,\"phase\":%u,\"mismatch\":%u,\"selector\":%u,\"io_result\":%u}\n",
           (unsigned long long)port.entry,(unsigned long long)port.initial.parent,
           driver.identity[X5_B_CU],driver.identity[X5_B_RB],ok?"true":"false",(unsigned long long)s.epoch,(unsigned long long)s.first,
           (unsigned long long)s.last,s.graphics,s.compute,s.submits,s.waits,s.passed,
           s.passed*x5ring::words,s.phase,s.mismatch,driver.last,driver.io);
    return ok?0:1;
}
