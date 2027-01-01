#include "material.hpp"
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>
#include <zstd.h>

namespace fly {
void loadMaterial(const Gpu &gpu, Image &target, const char *path, uint32_t layers) {
    constexpr uint32_t side = 1024, levels = 11;
    if (layers != 1 && layers != 2) {
        throw std::runtime_error("Invalid material layer count");
    }
    const size_t bytes = (4 * side * side - 1) / 3 * 4 * layers;
    FILE *file = fopen(path, "rb");
    if (!file) {
        throw std::runtime_error(std::string("Missing material ") + path);
    }
    std::vector<uint8_t> data(ZSTD_compressBound(bytes)), out(bytes);
    size_t read = fread(data.data(), 1, data.size(), file);
    bool eof = feof(file);
    fclose(file);
    if (!eof || ZSTD_decompress(out.data(), bytes, data.data(), read) != bytes ||
        out[bytes - 2] != 128 || (layers == 2 && out[bytes - 6] != 128)) {
        throw std::runtime_error(std::string("Bad surface data in ") + path);
    }
    target.upload(gpu, {side, side}, VK_FORMAT_R8G8B8A8_UNORM, out.data(), bytes, levels, layers);
}
} // namespace fly
