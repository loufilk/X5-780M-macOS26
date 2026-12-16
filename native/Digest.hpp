#pragma once
#include "Pins.hpp"
#if defined(__APPLE__)
#include <CommonCrypto/CommonDigest.h>
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#else
#include <openssl/sha.h>
#endif
namespace x5client {
inline bool sha256(const Pin &pin, const uint8_t *data) {
    uint8_t hash[32]{};
#if defined(__APPLE__)
    if (!CC_SHA256(data, pin.bytes, hash)) return false;
#elif defined(_WIN32)
    BCRYPT_ALG_HANDLE provider = nullptr;
    if (BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        return false;
    const auto result = BCryptHash(provider, nullptr, 0, const_cast<PUCHAR>(data),
                                   pin.bytes, hash, sizeof(hash));
    if (BCryptCloseAlgorithmProvider(provider, 0) < 0 || result < 0) return false;
#else
    if (!SHA256(data, pin.bytes, hash)) return false;
#endif
    static const char hex[] = "0123456789abcdef";
    for (unsigned i = 0; i < 32; ++i)
        if (pin.sha256[2*i] != hex[hash[i] >> 4] ||
            pin.sha256[2*i+1] != hex[hash[i] & 15]) return false;
    return !pin.sha256[64];
}
}
