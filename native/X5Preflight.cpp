// SPDX-License-Identifier: MIT
#include "X5RegistryIO.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

struct Object {
    io_object_t handle=0;
    Object()=default;
    Object(const Object &)=delete;
    ~Object(){if(handle)IOObjectRelease(handle);}
};
struct Iterator:Object{
    bool begin(const char *name){
        auto match=IOServiceMatching(name);
        return match && !IOServiceGetMatchingServices(kIOMainPortDefault,match,&handle) && handle;
    }
};
static int inventory(){
    Iterator boards;
    if(!boards.begin("IOPCIDevice"))return 3;
    unsigned matches=0;
    uint64_t id=0;
    for(;;){
        Object entry;
        entry.handle=IOIteratorNext(boards.handle);
        if(!entry.handle)break;
        uint64_t current=0;
        if(x5_board(entry.handle,&current)){id=current;++matches;}
    }
    if(!IOIteratorIsValid(boards.handle))return 3;
    Iterator services;
    if(!services.begin("PhxBringup"))return 3;
    Object service,extra;
    service.handle=IOIteratorNext(services.handle);
    if(service.handle)extra.handle=IOIteratorNext(services.handle);
    X5Status state{};
    const unsigned count=extra.handle?2u:service.handle?1u:0u;
    const bool valid=matches==1 && count==1 && x5_registry_stable(service.handle,&state) &&
        state.parent==id && IOIteratorIsValid(boards.handle);
    if(!IOIteratorIsValid(services.handle))return 3;
    printf("{\"mode\":\"registry\",\"boards\":%u,\"services_min\":%u,\"linked\":%s,"
           "\"client_opens\":0,\"selectors\":0",matches,count,valid?"true":"false");
    if(valid)printf(",\"service\":%" PRIu64 ",\"parent\":%" PRIu64 ",\"epoch\":%" PRIu64
           ",\"phase\":%u,\"startup\":%" PRIu64 ",\"boot\":%" PRIu64 ",\"mes\":%" PRIu64
           ",\"online\":%d,\"held\":%d,\"debug\":%d,\"ready\":%d,\"cu\":%" PRIu64
           ",\"rb\":%" PRIu64 ",\"vram_mib\":%" PRIu64 ",\"window_mib\":%" PRIu64,
           state.service,state.parent,state.epoch,state.phase,state.startup,state.boot,state.mes,
           state.online,state.held,state.debug,state.ready,state.cu,state.rb,state.layout.size>>20,state.layout.window>>20);
    puts("}");
    return !valid?4:state.phase==X5_HELD?5:0;
}
int main(int argc,const char **argv){
    return argc==2 && !strcmp(argv[1],"--registry")?inventory():2;
}
