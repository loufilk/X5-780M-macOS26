// Non-installing macOS 26 startup client. Never scans a firmware directory.
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include "Device.hpp"
#include "X5Idle.h"
#include "Digest.hpp"
using namespace x5client;

static bool snapshot(const char *dir, ImageSet &images) {
    const int fd = open(dir, O_RDONLY | O_NOFOLLOW | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return false;
    bool ok = images.load([&](const Pin &pin, uint8_t *out){
        const int file = openat(fd, pin.name, O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
        if (file < 0) return false;
        struct stat st{};
        bool valid = fstat(file, &st) == 0 && S_ISREG(st.st_mode) && st.st_size == pin.bytes;
        size_t off = 0;
        while (valid && off < pin.bytes) {
            ssize_t n = read(file, out + off, pin.bytes - off);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) { valid = false; break; }
            off += size_t(n);
        }
        uint8_t tail = 0;
        valid = valid && read(file, &tail, 1) == 0;
        return close(file) == 0 && valid;
    }, sha256);
    return close(fd) == 0 && ok;
}

int main(int argc, const char **argv){
    if (argc == 3 && !strcmp(argv[1], "--verify")) {
        ImageSet images;
        if (!snapshot(argv[2], images)) return 3;
        puts("{\"mode\":\"files\",\"pinned\":9,\"payloads\":18,\"device_calls\":0}");
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--probe")) {
        Device dev;
        Receipt r{};
        X5Layout layout{};
        if (!dev.connect() || !BootClient(dev,r).probe(layout) || !dev.finish(dev.initial.phase)) return 4;
        const auto state=dev.initial.startup;
        printf("{\"mode\":\"probe\",\"service\":%llu,\"parent\":%llu,\"epoch\":%llu,\"phase\":%u,\"state\":%llu,\"calls\":%u,\"firmware_writes\":0}\n",
               (unsigned long long)dev.entry,(unsigned long long)dev.initial.parent,
               (unsigned long long)dev.epoch,dev.initial.phase,(unsigned long long)state,r.calls);
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--idle-check")) {
        Device dev;
        Receipt r{};
        X5Layout layout{};
        if (geteuid()!=0 || !dev.connect(X5_QUEUES,true) || !BootClient(dev,r).probe(layout)) return 4;
        x5::IdleWindow w{};
        const uint64_t token=X5_IDLE_V1;
        for(unsigned i=0;i<16;++i){
            uint64_t out[X5_I_COUNT]{};
            uint32_t n=X5_I_COUNT;
            if((i && usleep(10000)) || dev.call(X5_SEL_IDLE,&token,1,nullptr,0,out,n) ||
               n!=X5_I_COUNT || !w.add(out,dev.epoch))return 7;
        }
        if(!dev.finish(X5_QUEUES))return 7;
        printf("{\"mode\":\"idle\",\"service\":%llu,\"parent\":%llu,\"epoch\":%llu,"
               "\"first\":%llu,\"last\":%llu,\"samples\":%u,\"pending\":%u,"
               "\"busy\":%u,\"idle\":%u,\"longest\":%u,\"writes\":0}\n",
               (unsigned long long)dev.entry,(unsigned long long)dev.initial.parent,
               (unsigned long long)dev.epoch,(unsigned long long)w.first,(unsigned long long)w.last,
               w.samples,w.pending,w.busy,w.idle,w.longest);
        return 0;
    }
    // Explicit lab-only action, one connection, no automatic load, retry or reset.
    if (argc == 4 && !strcmp(argv[1], "--initialize-x5") &&
        !strcmp(argv[2], "--acknowledge-device-writes")) {
        if (geteuid() != 0 || !argv[3][0]) return 5;
        ImageSet images;
        if (!snapshot(argv[3], images)) return 3;
        Device dev;
        if (!dev.connect(X5_COLD,true) || !dev.stable(0)) return 4;
        Receipt r{};
        const bool ok = BootClient(dev,r).start(images,dev.epoch) && dev.finish(X5_FIRMWARE);
        printf("{\"mode\":\"firmware\",\"service\":%llu,\"parent\":%llu,\"epoch\":%llu,\"ok\":%s,\"calls\":%u,"
               "\"failed_call\":%u,\"last_selector\":%u,\"io_result\":%u,"
               "\"chunks\":%u,\"bytes\":%u,\"loads\":%u,\"driver_if\":%u,\"pmfw\":%u}\n",
               (unsigned long long)dev.entry,(unsigned long long)dev.initial.parent,
               (unsigned long long)r.epoch, ok ? "true" : "false", r.calls, r.failed,
               r.last, r.transport, r.chunks, r.bytes, r.loads, r.driver, r.pmfw);
        if (!ok) {
            // Never inspect IOConnectCallMethod output on a failed transport.
            const uint32_t status=r.transport==uint32_t(kIOReturnIOError)?dev.rejection(r.command):0;
            const char *reason=r.acknowledged?"close-or-provider":status?"psp-rejection":
                r.transport==uint32_t(kIOReturnTimeout)?"timeout":r.transport?"io-error":
                r.malformed?"reply-size":"validation";
            fprintf(stderr,"{\"mode\":\"firmware-stop\",\"operation\":\"%s\",\"reason\":\"%s\","
                    "\"service\":%llu,\"parent\":%llu,\"epoch\":%llu,\"calls\":%u,"
                    "\"psp_command\":%u,\"payload\":%u,\"chunks\":%u,\"loads\":%u,"
                    "\"io_result\":%u,\"status_known\":%s,\"psp_status\":%u,\"retry\":false}\n",
                    r.acknowledged?"finish":r.operation,reason,
                    (unsigned long long)dev.entry,(unsigned long long)dev.initial.parent,
                    (unsigned long long)r.epoch,r.calls,r.command,r.payload,r.chunks,r.loads,
                    r.transport,status?"true":"false",status);
        }
        return ok ? 0 : 6;
    }
    fputs("X5Boot --verify DIRECTORY | --probe\n", stderr);
    return 2;
}
