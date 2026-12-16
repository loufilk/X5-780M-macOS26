#pragma once
#include "X5RegistryIO.h"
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
    bool phase(unsigned expected) const {
        X5Status now{};
        return expected && service && x5_registry_stable(service,&now) && now.phase==expected &&
            now.service==entry && now.parent==initial.parent && now.epoch==epoch &&
            x5_same(initial.layout,now.layout) && now.debug==initial.debug &&
            now.command==initial.command && now.flush==initial.flush &&
            (expected!=initial.phase || x5_equal_status(&initial,&now));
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
