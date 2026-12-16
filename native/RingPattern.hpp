#pragma once
#include <stdint.h>
#include <string.h>

namespace x5ring {
// Fixed patterns in one private BO. No caller-supplied address or PM4 data.
inline constexpr uint64_t lowVA = 0x100200000ull;
inline constexpr uint64_t highVA = 0xffff800100200000ull;
inline constexpr unsigned page = 1024, words = 4*page;
inline constexpr unsigned input = page+64, output = 2*page+64, fence = 3*page+32;
inline constexpr unsigned count = 32;
struct alignas(8) Arena { uint32_t w[words]; };
static_assert(sizeof(Arena) == 16384 && !(fence & 1));
inline uint32_t mix(uint32_t seed, uint32_t i) {
    uint32_t x = seed + (i+1)*0x9e3779b9u;
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    return x ^ (x >> 16);
}
struct Pattern {
    uint32_t seed;
    bool high;
    uint64_t base() const { return high ? highVA : lowVA; }
    uint32_t value(unsigned i) const { return mix(seed,i) ^ 0x58354350u; }
    void initialize(Arena &a) const {
        for (unsigned i = 0; i < words; ++i) a.w[i] = mix(~seed, i);
        for (unsigned i = 0; i < count; ++i) {
            a.w[input+i] = ~value(i);
            a.w[output+i] = ~value(count-1-i);
        }
        a.w[fence] = a.w[fence+1] = UINT32_MAX;
    }
    // One 64-dword WRITE_DATA writes 60 words. The first 32 become
    // the next queue's source. Padding is independently checked.
    unsigned write(Arena &a) const {
        uint64_t target = base() + 4*input;
        a.w[0] = 0xc03e3700u;
        a.w[1] = 0x00100500u;
        a.w[2] = uint32_t(target);
        a.w[3] = uint32_t(target >> 32);
        for (unsigned i = 0; i < 60; ++i) a.w[i+4] = value(i);
        return 64;
    }
    // Read through memory via L2, write to the other page with confirmation.
    // Reverse the order so that an identity copy cannot satisfy the result.
    unsigned copy(Arena &a) const {
        for (unsigned i = 0; i < count; ++i) {
            uint32_t *p = a.w + i*6;
            const uint64_t from = base() + 4*(input+count-1-i);
            const uint64_t to = base() + 4*(output+i);
            p[0] = 0xc0044000u;
            p[1] = 0x00100502u;
            p[2] = uint32_t(from);
            p[3] = uint32_t(from >> 32);
            p[4] = uint32_t(to);
            p[5] = uint32_t(to >> 32);
        }
        return 6*count;
    }
    // Compare every dword, including the command page, untouched guards,
    // source data, destination data and both halves of the user fence.
    unsigned mismatch(const volatile Arena &a, bool copied, uint64_t seq) const {
        if (!seq || seq == UINT64_MAX) return fence;
        Arena ref;
        initialize(ref);
        write(ref);
        for (unsigned i = 0; i < 60; ++i) ref.w[input+i] = value(i);
        if (copied) {
            copy(ref);
            for (unsigned i = 0; i < count; ++i) ref.w[output+i] = value(count-1-i);
        }
        ref.w[fence] = uint32_t(seq);
        ref.w[fence+1] = uint32_t(seq >> 32);
        for (unsigned i = 0; i < words; ++i)
            if (a.w[i] != ref.w[i]) return i;
        return words;
    }
};
}
