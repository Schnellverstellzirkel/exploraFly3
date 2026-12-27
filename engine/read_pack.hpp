#pragma once
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <zstd.h>

namespace fly {
// Limit both the file and frame size before allocating. The DEM is a
// streaming zstd frame without a declared size. Its dimensions are fixed.
inline std::vector<uint8_t> readPack(const std::string &name, size_t limit, bool fixed = false) {
    std::ifstream file(name, std::ios::binary | std::ios::ate);
    const auto n = file.tellg();
    if (n <= 0 || size_t(n) > ZSTD_compressBound(limit)) {
        throw std::runtime_error("Missing or invalid " + name);
    }
    std::vector<uint8_t> packed(static_cast<size_t>(n));
    if (!file.seekg(0).read(reinterpret_cast<char *>(packed.data()), n)) {
        throw std::runtime_error("Short read of " + name);
    }
    auto size = fixed ? limit : ZSTD_getFrameContentSize(packed.data(), packed.size());
    if (!size || size > limit) {
        throw std::runtime_error("Invalid decompressed size of " + name);
    }
    std::vector<uint8_t> data(size);
    if (ZSTD_decompress(data.data(), data.size(), packed.data(), packed.size()) != size) {
        throw std::runtime_error("Corrupt " + name);
    }
    return data;
}
} // namespace fly
