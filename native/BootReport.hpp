#pragma once
#include <stdio.h>
#include "BootClient.hpp"

namespace x5client {
// Both the production path and the host replay use this exact serializer.
// A device may supply a status only for an independently bound I/O failure.
template<class Provider>
int reportFirmware(Provider &dev, const Receipt &r, bool ok) {
    printf("{\"mode\":\"firmware\",\"service\":%llu,\"parent\":%llu,\"epoch\":%llu,\"ok\":%s,\"calls\":%u,"
           "\"failed_call\":%u,\"last_selector\":%u,\"io_result\":%u,"
           "\"chunks\":%u,\"bytes\":%u,\"loads\":%u,\"driver_if\":%u,\"pmfw\":%u}\n",
           (unsigned long long)dev.entry,(unsigned long long)dev.initial.parent,
           (unsigned long long)r.epoch, ok ? "true" : "false", r.calls, r.failed,
           r.last, r.transport, r.chunks, r.bytes, r.loads, r.driver, r.pmfw);
    if (!ok) {
        // Never inspect IOConnectCallMethod output on a failed transport.
        const uint32_t status=r.transport==uint32_t(kIOReturnIOError)?dev.rejection(r.command):0;
        uint32_t bytes=0;
        const bool different=r.command==1 && r.transport==uint32_t(kIOReturnUnsupported) &&
                             dev.tmrMismatch(bytes);
        const char *reason=r.acknowledged?"close-or-provider":different?"tmr-size":status?"psp-rejection":
            r.transport==uint32_t(kIOReturnTimeout)?"timeout":r.transport?"io-error":
            r.malformed?"reply-size":"validation";
        fprintf(stderr,"{\"mode\":\"firmware-stop\",\"operation\":\"%s\",\"reason\":\"%s\","
                "\"service\":%llu,\"parent\":%llu,\"epoch\":%llu,\"calls\":%u,"
                "\"psp_command\":%u,\"payload\":%u,\"chunks\":%u,\"loads\":%u,"
                "\"io_result\":%u,\"status_known\":%s,\"psp_status\":%u,\"retry\":false",
                r.acknowledged?"finish":r.operation,reason,
                (unsigned long long)dev.entry,(unsigned long long)dev.initial.parent,
                (unsigned long long)r.epoch,r.calls,r.command,r.payload,r.chunks,r.loads,
                r.transport,status?"true":"false",status);
        if(different)fprintf(stderr,",\"requested_bytes\":%u",bytes);
        fputs("}\n",stderr);
    }
    return ok ? 0 : 6;
}
}
