#pragma once
#include "Pins.hpp"
#include "X5Firmware.hpp"
#include "X5Boot.hpp"
#include <stdlib.h>
#include <string.h>

namespace x5client {
// The only mutable access to image memory belongs to the reader, before any
// transport exists. A failed read cannot expose a partially usable plan.
class ImageSet {
    uint8_t *block = nullptr;
    const uint8_t *spans[18]{};
    bool complete = false;
public:
    ImageSet() = default;
    ImageSet(const ImageSet &) = delete;
    ImageSet &operator=(const ImageSet &) = delete;
    ~ImageSet(){ free(block); }
    const uint8_t *data(unsigned i) const {
        return complete && i < 18 ? spans[i] : nullptr;
    }
    template<class Read, class Hash>
    bool load(Read reader, Hash digest) {
        if (block) return false;
        block = static_cast<uint8_t *>(malloc(image_bytes));
        if (!block) return false;
        const uint8_t *parts[9]{};
        uint64_t sizes[9]{};
        size_t used = 0;
        for (unsigned i = 0; i < 9; ++i) {
            const Pin &pin = pins[i];
            uint8_t *p = block + used;
            if (!pin.bytes || pin.bytes > image_bytes - used ||
                !reader(pin, p) || !digest(pin, p)) return false;
            parts[i] = p;
            sizes[i] = pin.bytes;
            used += pin.bytes;
        }
        x5fw::FwLoad plan[17]{};
        uint32_t off = 0, bytes = 0;
        if (used != image_bytes || x5fw::fw_plan(parts, sizes, plan) != 17 ||
            !x5fw::toc_payload(parts[8], sizes[8], off, bytes) ||
            off != 256 || bytes != x5::payloads[0].size) return false;
        spans[0] = parts[8] + off;
        for (unsigned i = 1; i < 18; ++i) {
            const auto &p = plan[i - 1];
            const auto &target = x5::payloads[i];
            const unsigned file = unsigned(p.file);
            if (file >= 8 || p.offset > sizes[file] || p.size > sizes[file] - p.offset ||
                p.size != target.size || p.fw_type != target.kind || p.dst != target.offset)
                return false;
            spans[i] = parts[file] + p.offset;
        }
        // Exercise the same per-chunk policy as the kernel before any call.
        x5::Startup proof;
        using Step = x5::Startup::Step;
        for (unsigned i = 0; i < 18; ++i) {
            const auto &target = x5::payloads[i];
            for (uint32_t offset = 0; offset < target.size;) {
                uint32_t n = target.size - offset;
                if (n > 4096) n = 4096;
                if (!proof.stage(target.offset + offset, spans[i] + offset, n)) return false;
                offset += n;
            }
            if (!proof.complete(i ? Step::Load : Step::Toc, true, 0)) return false;
            if (!i && !proof.complete(Step::Reserve, true, 0)) return false;
        }
        complete = proof.step() == Step::Autoload;
        return complete;
    }
};
}
