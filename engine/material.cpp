#include "material.hpp"
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>
#include <zstd.h>

namespace fly {
void loadMaterial(const Gpu &gpu, Image &target, const char *path) {
    constexpr uint32_t side = 1024, levels = 11;
    constexpr size_t bytes = (4 * side * side - 1) / 3 * 4;
    FILE *file = fopen(path, "rb");
    if (!file) {
        throw std::runtime_error(std::string("Missing material ") + path);
    }
    std::vector<uint8_t> data(ZSTD_compressBound(bytes)), out(bytes);
    size_t read = fread(data.data(), 1, data.size(), file);
    bool eof = feof(file);
    fclose(file);
    if (!eof || ZSTD_decompress(out.data(), bytes, data.data(), read) != bytes ||
        out[bytes - 2] != 128) {
        throw std::runtime_error(std::string("Bad surface data in ") + path);
    }
    target.upload(gpu, {side, side}, VK_FORMAT_R8G8B8A8_UNORM, out.data(), bytes, levels);
}
} // namespace fly
