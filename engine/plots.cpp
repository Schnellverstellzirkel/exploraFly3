#include "plots.hpp"
#include "plots_data.hpp"
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <zstd.h>

namespace fly {
std::unique_ptr<plots::Atlas> plots::read(const char *path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto length = file.tellg();
    if (length <= 0 || std::size_t(length) > ZSTD_compressBound(sizeof(Atlas))) {
        throw std::runtime_error(std::string("Invalid farm survey ") + path);
    }
    auto packed = std::make_unique_for_overwrite<char[]>(std::size_t(length));
    if (!file.seekg(0).read(packed.get(), length)) {
        throw std::runtime_error("Incomplete farm survey");
    }
    return decode({packed.get(), std::size_t(length)});
}

std::unique_ptr<plots::Atlas> plots::decode(std::span<const char> packed) {
    if (packed.empty() || ZSTD_getFrameContentSize(packed.data(), packed.size()) != sizeof(Atlas)) {
        throw std::runtime_error("Invalid farm atlas dimensions");
    }
    auto atlas = std::make_unique_for_overwrite<Atlas>();
    if (ZSTD_decompress(atlas.get(), sizeof(Atlas), packed.data(), packed.size()) !=
            sizeof(Atlas) ||
        atlas->header != signature) {
        throw std::runtime_error("Damaged farm atlas");
    }
    return atlas;
}

void loadPlots(const Gpu &gpu, Image &image, const Terrain &field, const char *path) {
    bool needed = false;
    for (int y = 0; y < field.height / gridSide; ++y) {
        for (int x = 0; x < field.width / gridSide; ++x) {
            needed |= field.regions.at(x, y) == Region::olden;
        }
    }
    constexpr auto format = VK_FORMAT_R8G8B8A8_UNORM;
    if (!needed) {
        constexpr plots::Pixel zero{};
        image.upload(gpu, {1, 1}, format, &zero, sizeof(zero));
        return;
    }
    auto atlas = plots::read(path);
    image.upload(gpu, {plots::width, plots::height}, format, atlas->texels.data(),
                 sizeof(atlas->texels), plots::levels);
}
} // namespace fly
