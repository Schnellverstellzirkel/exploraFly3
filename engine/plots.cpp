#include "plots.hpp"
#include "plots_data.hpp"
#include <algorithm>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <zstd.h>

namespace fly {
namespace {
struct Meadow {
    static constexpr int height = 1200;
    // Four levels. In units of the 1/8-resolution level there are
    // 64 + 16 + 4 + 1 texels, with no partial rows.
    static constexpr int count = plots::width * height / 64 * 85;
    static constexpr std::array<uint8_t, 8> signature{
        'E', 'F', 'M', '2', uint8_t(plots::width), plots::width >> 8, uint8_t(height), height >> 8};

    std::array<uint8_t, 8> header;
    std::array<plots::Pixel, count> texels;
};
static_assert(plots::levels == 4 && Meadow::height % 8 == 0);

template <class T>
std::unique_ptr<T> unpack(std::span<const char> packed, const auto &signature) {
    if (packed.empty() || ZSTD_getFrameContentSize(packed.data(), packed.size()) != sizeof(T)) {
        throw std::runtime_error("Invalid farm atlas dimensions");
    }
    auto atlas = std::make_unique_for_overwrite<T>();
    if (ZSTD_decompress(atlas.get(), sizeof(T), packed.data(), packed.size()) != sizeof(T) ||
        atlas->header != signature) {
        throw std::runtime_error("Damaged farm atlas");
    }
    return atlas;
}

template <class T>
std::unique_ptr<T> readAtlas(const char *path, const auto &signature) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto length = file.tellg();
    if (length <= 0 || std::size_t(length) > ZSTD_compressBound(sizeof(T))) {
        throw std::runtime_error(std::string("Invalid farm survey ") + path);
    }
    auto packed = std::make_unique_for_overwrite<char[]>(std::size_t(length));
    if (!file.seekg(0).read(packed.get(), length)) {
        throw std::runtime_error("Incomplete farm survey");
    }
    return unpack<T>({packed.get(), std::size_t(length)}, signature);
}
} // namespace

std::unique_ptr<plots::Atlas> plots::read(const char *path) {
    return readAtlas<Atlas>(path, signature);
}

std::unique_ptr<plots::Atlas> plots::decode(std::span<const char> packed) {
    return unpack<Atlas>(packed, signature);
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
    // Append the 10 m valley pages after the two original 2 m lidar
    // rectangles at each level, preserving their gutters and alignment.
    constexpr int count = plots::texelCount + Meadow::count;
    auto combined = std::make_unique_for_overwrite<plots::Pixel[]>(count);
    {
        auto atlas = plots::read(path);
        auto meadow = readAtlas<Meadow>("assets/olden.plots.meadow.zst", Meadow::signature);
        auto dst = combined.get();
        auto src = meadow->texels.data();
        for (int level = 0; level < plots::levels; ++level) {
            auto begin = atlas->texels.data() + plots::mipOffset(level);
            int width = plots::width >> level;
            dst = std::copy_n(begin, width * (plots::height >> level), dst);
            int cells = width * (Meadow::height >> level);
            dst = std::copy_n(src, cells, dst);
            src += cells;
        }
    }
    image.upload(gpu, {plots::width, plots::height + Meadow::height}, format, combined.get(),
                 count * sizeof(plots::Pixel), plots::levels);
}
} // namespace fly
