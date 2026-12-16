// Non-installing macOS 26 startup client. Never scans a firmware directory.
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include "Device.hpp"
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
        uint64_t state = 0;
        if (!dev.connect() || !dev.number(CFSTR("phx-x5-startup"), state) || state > 2 ||
            !dev.stable(state) || !BootClient(dev,r).probe(layout) || !dev.stable(state)) return 4;
        printf("{\"mode\":\"probe\",\"state\":%llu,\"calls\":%u,\"firmware_writes\":0}\n",
               (unsigned long long)state, r.calls);
        return 0;
    }
    fputs("X5Boot --verify DIRECTORY | --probe\n", stderr);
    return 2;
}
