#include "survey.hpp"
#include "resident_pages.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <zstd.h>

namespace fly {
namespace {
std::vector<uint16_t> readTile(const char *path) {
    auto close = [](FILE *p) { std::fclose(p); };
    std::unique_ptr<FILE, decltype(close)> f(std::fopen(path, "rb"), close);
    if (!f || std::fseek(f.get(), 0, SEEK_END)) {
        throw std::runtime_error(std::string("Missing cover ") + path);
    }
    long bytes = std::ftell(f.get());
    std::rewind(f.get());
    if (bytes <= 0 || size_t(bytes) > ZSTD_compressBound(gridArea * 2)) {
        throw std::runtime_error("Invalid cover size");
    }
    auto in = resident::zeroGrid<uint8_t>(bytes);
    auto data = resident::zeroGrid<uint16_t>(gridArea);
    if (std::fread(in.data(), 1, bytes, f.get()) != in.size() ||
        ZSTD_decompress(data.data(), gridArea * 2, in.data(), in.size()) != gridArea * 2) {
        throw std::runtime_error(std::string("Bad land cover in ") + path);
    }
    return data;
}

// Integrate each crown's projected area into neighbouring survey cells.
// Keep the original cells for procedural forest generation. Feeding that
// generator this extra canopy would produce a second forest under the first.
void blendPlantings(std::span<const Survey::Plant> plants, unsigned region,
                    std::span<const uint16_t> data, uint8_t *dst, bool packed) {
    if (plants.empty()) {
        return;
    }

    struct Splat {
        unsigned index;
        float optical;
    };

    std::vector<Splat> area;
    area.reserve(plants.size() * 4);
    for (auto &p : plants) {
        if (p.key / Survey::pages != region) {
            continue;
        }
        unsigned page = p.key % Survey::pages;
        double x = (128 * (page % 320) + (p.tree.x + .5) / 16.) * .1 - .5;
        double y = (128 * (page / 320) + (p.tree.y + .5) / 16.) * .1 - .5;
        int i = int(std::floor(x)), j = int(std::floor(y));
        double r = p.tree.radius / 32.;
        for (int v = j; v <= j + 1; ++v) {
            for (int u = i; u <= i + 1; ++u) {
                if (unsigned(u) >= gridSide || unsigned(v) >= gridSide) {
                    continue;
                }
                double weight = (1. - std::abs(x - u)) * (1. - std::abs(y - v));
                area.push_back({unsigned(u + v * gridSide), float(weight * pi * r * r * .01)});
            }
        }
    }
    std::sort(area.begin(), area.end(), [](auto &a, auto &b) { return a.index < b.index; });
    for (size_t i = 0; i < area.size();) {
        auto index = area[i].index;
        float sum = 0.f;
        do {
            sum += area[i++].optical;
        } while (i < area.size() && area[i].index == index);
        auto cell = data[index];
        unsigned b = 15 - unsigned(std::lround((15 - (cell >> 12)) * std::exp(-sum)));
        if (packed) {
            uint16_t word = uint16_t((cell & 4095u) | (b << 12));
            std::memcpy(dst + index * 2, &word, 2);
        } else {
            dst[index * 4 + 2] = uint8_t(17 * b);
        }
    }
}
} // namespace

void Survey::read(const Terrain &field) {
    constexpr std::array names{"assets/fjord.veg", "assets/olden.veg"};
    const auto &path = field.surveyPath;
    if (!path.empty() && (field.width != gridSide || field.height != gridSide ||
                          field.regions.at(0, 0) != Region::fjord)) {
        throw std::invalid_argument("Invalid alternate cover layout");
    }
    std::array<bool, names.size()> needed{};
    for (int j = 0; j < field.height / gridSide; ++j) {
        for (int i = 0; i < field.width / gridSide; ++i) {
            auto index = unsigned(field.regions.at(i, j));
            if (index < needed.size()) {
                needed[index] = true;
            }
        }
    }
    // A survey can be reused for a different atlas. Preserve shared tiles
    // and publish a new source only once all required data has decoded.
    decltype(cells) next;
    for (size_t i = 0; i < cells.size(); ++i) {
        if (needed[i] && (cells[i].empty() || source != path)) {
            next[i] = readTile(path.empty() ? names[i] : path.c_str());
        }
    }
    source = path;
    clearance.clear();
    planted.clear();
    for (size_t i = 0; i < cells.size(); ++i) {
        if (!needed[i] || !next[i].empty()) {
            cells[i] = std::move(next[i]);
        }
    }
}

void Survey::upload(const Gpu &gpu, Image &image) const {
    VkFormatProperties format;
    vkGetPhysicalDeviceFormatProperties(gpu.physical, VK_FORMAT_B4G4R4A4_UNORM_PACK16, &format);
    constexpr VkFormatFeatureFlags needed = VK_FORMAT_FEATURE_TRANSFER_DST_BIT |
                                            VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
                                            VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    const bool packed = (format.optimalTilingFeatures & needed) == needed;
    const VkFormat fmt = packed ? VK_FORMAT_B4G4R4A4_UNORM_PACK16 : VK_FORMAT_R8G8B8A8_UNORM;
    const unsigned bytes = packed ? 2 : 4;
    unsigned tiles = 0;
    for (const auto &data : cells) {
        if (!data.empty()) {
            if (data.size() != gridArea) {
                throw std::invalid_argument("Incomplete survey tile");
            }
            ++tiles;
        }
    }
    if (!tiles) {
        constexpr uint32_t zero{};
        image.upload(gpu, {1, 1}, fmt, &zero, bytes);
        return;
    }
    VkExtent2D extent{gridSide, tiles * gridSide};
    image.create(gpu, extent, fmt, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    // Keep CPU cells for forest placement. Concatenate or expand each tile
    // directly into the coherent upload buffer in shader sampling order.
    Buffer stage;
    stage.create(gpu, tiles * gridArea * bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    auto dst = static_cast<uint8_t *>(stage.ptr);
    for (unsigned region = 0; region < cells.size(); ++region) {
        const auto &data = cells[region];
        if (data.empty()) {
            continue;
        }
        if (packed) {
            std::memcpy(dst, data.data(), data.size() * 2);
        } else {
            for (size_t j = 0; j < data.size(); ++j) {
                for (int c = 0; c < 4; ++c) {
                    dst[j * 4 + c] = uint8_t(17 * ((data[j] >> (4 * ((c + 1) & 3))) & 15));
                }
            }
        }
        blendPlantings(planted, region, data, dst, packed);
        dst += data.size() * bytes;
    }
    auto cmd = gpu.begin();
    image.transition(cmd, copyTo);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {extent.width, extent.height, 1};
    vkCmdCopyBufferToImage(cmd, stage.handle, image.handle, copyTo.layout, 1, &copy);
    image.transition(cmd, sampled);
    gpu.finish(cmd);
}
} // namespace fly
