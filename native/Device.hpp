#pragma once
#include "X5RegistryIO.h"
#include "X5Boot.hpp"
#ifndef X5_REGISTRY_FIXTURE
#include "BootClient.hpp"
#endif

namespace x5client {
struct Device {
    io_service_t service = IO_OBJECT_NULL;
    io_connect_t port = IO_OBJECT_NULL;
    X5Status initial{};
    uint64_t entry = 0, epoch = 0;
    Device() = default;
    Device(const Device &) = delete;
    Device &operator=(const Device &) = delete;
    ~Device() {
        if (port) IOServiceClose(port);
        if (service) IOObjectRelease(service);
    }
    // Called only on a failed command while the same service and port
    // are still held. Ignore a missing, stale or changing diagnostic.
    uint64_t failureSample(CFStringRef field) const {
        if(!port || !service || initial.phase!=X5_COLD ||
           !initial.debug || !epoch)return 0;
        X5Status a{},b{};
        uint64_t first=0,second=0;
        if(!x5_registry_read(service,&a) || a.service!=entry || a.parent!=initial.parent ||
           a.epoch!=epoch || !a.online || a.held || !a.debug || a.ready ||
           a.boot!=X5_RESERVED || a.mes!=X5_IDLE || a.startup!=1 ||
           a.command!=initial.command || a.flush!=initial.flush || !x5_same(a.layout,initial.layout) ||
           !x5_number(service,field,&first) || !x5_number(service,field,&second) || first!=second ||
           !x5_registry_read(service,&b) || !x5_equal_status(&a,&b))return 0;
        return first;
    }
    uint32_t rejection(unsigned ordinal) const {
        if(!ordinal || ordinal>20)return 0;
        return x5::pspFailure(failureSample(CFSTR("phx-x5-psp-stop")),epoch,ordinal);
    }
    bool tmrMismatch(uint32_t &size) const {
        return x5::tmrMismatch(failureSample(CFSTR("phx-x5-tmr-stop")),epoch,size);
    }
    bool phaseOf(io_service_t selected,unsigned expected) const {
        X5Status now{};
        return expected && selected && x5_registry_stable(selected,&now) && now.phase==expected &&
            now.service==entry && now.parent==initial.parent && now.epoch==epoch &&
            x5_same(initial.layout,now.layout) && now.debug==initial.debug &&
            now.command==initial.command && now.flush==initial.flush &&
            (expected!=initial.phase || x5_equal_status(&initial,&now));
    }
    bool phase(unsigned expected) const { return phaseOf(service,expected); }
    // Never retry a close of uncertain status. Check the unique current provider
    // after closing, since the last client release may change readiness.
    bool finish(unsigned expected) {
        const auto owned=port;
        if(!owned)return false;
        port=IO_OBJECT_NULL;
        if(IOServiceClose(owned)!=KERN_SUCCESS)return false;
        io_iterator_t iter=IO_OBJECT_NULL;
        auto match=IOServiceMatching("PhxBringup");
        if(!match || IOServiceGetMatchingServices(kIOMainPortDefault,match,&iter) || !iter)return false;
        const auto selected=IOIteratorNext(iter),extra=IOIteratorNext(iter);
        const bool ok=selected && !extra && phaseOf(selected,expected) && IOIteratorIsValid(iter);
        if(extra)IOObjectRelease(extra);
        if(selected)IOObjectRelease(selected);
        IOObjectRelease(iter);
        return ok;
    }
    bool stable(uint64_t state) const {
        return state==initial.startup && phase(initial.phase);
    }
    bool connect(unsigned required=0,bool debug=false) {
        if (service || port) return false;
        io_iterator_t iter = IO_OBJECT_NULL;
        auto match = IOServiceMatching("PhxBringup");
        if (!match || IOServiceGetMatchingServices(kIOMainPortDefault, match, &iter) || !iter)
            return false;
        service = IOIteratorNext(iter);
        io_service_t extra = IOIteratorNext(iter);
        const bool unique = service && !extra && IOIteratorIsValid(iter);
        if (extra) IOObjectRelease(extra);
        IOObjectRelease(iter);
        if (!unique || !x5_registry_stable(service,&initial) || !initial.phase ||
            (required && initial.phase!=required) || (debug && !initial.debug)) return false;
        entry=initial.service;
        epoch=initial.epoch;
        return IOServiceOpen(service,mach_task_self(),PHXN_UC_TYPE,&port)==KERN_SUCCESS &&
            port && phase(initial.phase);
    }
    uint32_t call(uint32_t op, const uint64_t *in, uint32_t n,
                  const uint8_t *data, uint32_t size, uint64_t *out, uint32_t &count) {
        if (!port) return kIOReturnNotOpen;
        const auto kr=IOConnectCallMethod(port, op, in, n, data, size, count ? out : nullptr,
                                          &count, nullptr, nullptr);
        if(!kr && op==X5_SEL_LAYOUT && (!out || count!=4 ||
           !x5_same(initial.layout,{out[0],out[1],out[2],out[3]})))return kIOReturnNotReady;
        return kr;
    }
};
}
