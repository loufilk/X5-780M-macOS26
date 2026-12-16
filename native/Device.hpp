#pragma once
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include "BootClient.hpp"

namespace x5client {
struct Device {
    io_service_t service = IO_OBJECT_NULL;
    io_connect_t port = IO_OBJECT_NULL;
    uint64_t entry = 0, epoch = 0;
    Device() = default;
    Device(const Device &) = delete;
    Device &operator=(const Device &) = delete;
    ~Device() {
        if (port) IOServiceClose(port);
        if (service) IOObjectRelease(service);
    }
    bool number(CFStringRef key, uint64_t &out) const {
        auto item = IORegistryEntryCreateCFProperty(service, key, kCFAllocatorDefault, 0);
        if (!item) return false;
        int64_t value = 0;
        const bool ok = CFGetTypeID(item) == CFNumberGetTypeID() &&
            CFNumberGetValue(static_cast<CFNumberRef>(item), kCFNumberSInt64Type, &value) &&
            value >= 0;
        CFRelease(item);
        if (ok) out = static_cast<uint64_t>(value);
        return ok;
    }
    bool stable(uint64_t state) const {
        uint64_t id = 0, seq = 0, startup = 0, layout = 0;
        return service && !IORegistryEntryGetRegistryEntryID(service, &id) && id == entry &&
            number(CFSTR("phx-x5-layout"), layout) && layout == X5_LAYOUT_V1 &&
            number(CFSTR("phx-x5-startup"), startup) && startup == state &&
            number(CFSTR("phx-x5-wake-epoch"), seq) && seq == epoch;
    }
    bool connect() {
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
        if (!unique || !IOObjectConformsTo(service, "PhxBringup") ||
            IORegistryEntryGetRegistryEntryID(service, &entry) || !entry ||
            !number(CFSTR("phx-x5-wake-epoch"), epoch)) return false;
        return IOServiceOpen(service, mach_task_self(), PHXN_UC_TYPE, &port) == KERN_SUCCESS && port;
    }
    uint32_t call(uint32_t op, const uint64_t *in, uint32_t n,
                  const uint8_t *data, uint32_t size, uint64_t *out, uint32_t &count) {
        if (!port) return kIOReturnNotOpen;
        return IOConnectCallMethod(port, op, in, n, data, size, count ? out : nullptr,
                                   &count, nullptr, nullptr);
    }
};
}
