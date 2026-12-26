#pragma once
#include "crowns.hpp"
#include <bit>
#include <cstring>
#include <span>
#if defined(__x86_64__) && defined(__GNUC__)
#include <nmmintrin.h>
#endif

namespace fly::crown_file {
struct Header {
    uint32_t magic = 0x32434645; // EFC2, little-endian
    uint32_t count{}, checksum{};
};

static_assert(sizeof(Header) == 12 && std::endian::native == std::endian::little);

// Castagnoli CRC over the array's object representation.
inline uint32_t portable(std::span<const std::byte> bytes) {
    uint32_t value = ~0u;
    for (auto byte : bytes) {
        value ^= uint32_t(byte);
        for (int i = 0; i < 8; i++) {
            value = (value >> 1) ^ ((0u - (value & 1u)) & 0x82f63b78u);
        }
    }
    return ~value;
}

#if defined(__x86_64__) && defined(__GNUC__)
__attribute__((target("sse4.2"))) inline uint32_t hardware(std::span<const std::byte> bytes) {
    uint32_t value = ~0u;
    while (bytes.size() >= 8) {
        uint64_t word;
        std::memcpy(&word, bytes.data(), 8);
        value = uint32_t(_mm_crc32_u64(value, word));
        bytes = bytes.subspan(8);
    }
    for (auto byte : bytes) {
        value = _mm_crc32_u8(value, uint8_t(byte));
    }
    return ~value;
}
#endif

inline uint32_t crc32c(std::span<const std::byte> bytes) {
#if defined(__x86_64__) && defined(__GNUC__)
    if (__builtin_cpu_supports("sse4.2")) {
        return hardware(bytes);
    }
#endif
    return portable(bytes);
}

inline uint32_t checksum(std::span<const Crown> records) {
    return crc32c(std::as_bytes(records));
}
} // namespace fly::crown_file
