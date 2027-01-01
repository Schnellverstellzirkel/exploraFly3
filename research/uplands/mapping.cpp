// Verify the compact layer assignments and the generated tree mask. This
// lab wraps image creation for readback, leaving the renderer untouched.
#include "regional.hpp"
#include "survey.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <zstd.h>

extern "C" VkResult __real_vkCreateImage(VkDevice, const VkImageCreateInfo *,
                                         const VkAllocationCallbacks *, VkImage *);

extern "C" VkResult __wrap_vkCreateImage(VkDevice device, const VkImageCreateInfo *src,
                                         const VkAllocationCallbacks *a, VkImage *out) {
    auto info = *src;
    info.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    return __real_vkCreateImage(device, &info, a, out);
}

namespace {
using namespace fly;
using Bytes = std::vector<uint8_t>;
constexpr unsigned base = 512 * 512 * 4, layer = (4 * base - 4) / 3;

Bytes decode(const char *file, unsigned bytes) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in) {
        throw std::runtime_error(file);
    }
    Bytes data(in.tellg()), result(bytes);
    if (!in.seekg(0).read(reinterpret_cast<char *>(data.data()), data.size()) ||
        ZSTD_decompress(result.data(), bytes, data.data(), data.size()) != bytes) {
        throw std::runtime_error(file);
    }
    return result;
}

void checkTrees(const Survey &raw, const Survey &visible, const Bytes &atlas) {
    // Map each 10 m cell back to the original page instead of predicting
    // how many of the clear cells a particular cover survey has populated.
    constexpr std::array cleared{8925u, 18402u};
    for (unsigned region = 0; region < 2; ++region) {
        unsigned changed = 0, selected = 0;
        for (unsigned i = 0; i < gridArea; ++i) {
            unsigned x = i % gridSide, y = i / gridSide;
            unsigned header = 4 * (y / 16 * 512 + region * 256 + x / 16);
            unsigned id = atlas.at(header + 2) + 256u * atlas.at(header + 3);
            // Last 32 bytes of each 176 byte page, little-endian bit order.
            unsigned bit = 16 * (y % 16) + x % 16;
            bool stream =
                id && (atlas.at(512 * 256 * 4 + 176 * id - 32 + bit / 8) & (1u << (bit % 8)));
            if (stream && region && x >= 2328 && x <= 2737 && y >= 2148 && y <= 2557) {
                throw std::runtime_error("Measured Olden swath affected");
            }
            unsigned before = raw.cells[region][i], after = visible.cells[region][i];
            if (after != (stream ? before & 4095 : before)) {
                throw std::runtime_error("Incorrect stream clearance");
            }
            selected += stream;
            changed += before != after;
        }
        if (selected != cleared[region] || !changed) {
            throw std::runtime_error("Empty canopy or changed drainage bitmap");
        }
        std::printf("Region %u, %u generated canopy cells cleared\n", region, changed);
    }
}
} // namespace

int main() try {
    using namespace fly;
    Gpu gpu;
    gpu.open();
    auto grass = decode("assets/grass.mat.zst", 2 * layer);
    auto dunes = decode("assets/aeolian.mat.zst", 2 * layer);
    auto cascade = decode("assets/cascades.zst", base);
    auto heath = decode("assets/heath.mat.zst", layer - base);
    auto canyon = decode("assets/wall.mat.zst", layer);
    const Bytes empty(base);
    for (unsigned mask = 0; mask <= 8; ++mask) {
        bool alternate = mask == 8;
        Terrain field;
        field.width = 4 * gridSide;
        field.height = gridSide;
        std::vector<const uint8_t *> expected{grass.data(), grass.data() + layer};
        for (unsigned i = 0; i < 4; ++i) {
            field.regions.set(i, 0, Region::skye);
        }
        if (mask & 1) {
            field.regions.set(0, 0, Region::dunes);
            expected.push_back(dunes.data());
            expected.push_back(dunes.data() + layer);
        }
        if (mask & 2) {
            field.regions.set(1, 0, Region::canyon);
        }
        if (mask & 4) {
            field.regions.set(2, 0, Region::fjord);
            field.regions.set(3, 0, Region::olden);
            expected.push_back(cascade.data());
        }
        if (alternate) {
            field.width = gridSide;
            field.regions.set(0, 0, Region::fjord);
            field.surveyPath = "assets/tafjord.veg";
            expected.push_back(empty.data());
        }
        if (mask & 2) {
            expected.push_back(canyon.data());
        }
        Image image;
        Survey cover, raw;
        if (mask >= 7) {
            raw.read(field);
            cover = raw;
        }
        loadGrass(gpu, image, &field, &cover);
        if (mask == 7) {
            checkTrees(raw, cover, cascade);
        } else if (alternate && raw.cells != cover.cells) {
            throw std::runtime_error("Alternate survey affected");
        }
        if (image.range.layerCount != expected.size()) {
            throw std::runtime_error("Wrong layer count");
        }
        Buffer copy;
        size_t start = base * expected.size();
        copy.create(gpu, start + heath.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        auto cmd = gpu.begin();
        image.transition(cmd, copyFrom);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, image.range.layerCount};
        region.imageExtent = {512, 512, 1};
        vkCmdCopyImageToBuffer(cmd, image.handle, copyFrom.layout, copy.handle, 1, &region);
        bool fjords = (mask & 4) || alternate;
        if (fjords) {
            region.imageSubresource.baseArrayLayer = (mask & 1) ? 4 : 2;
            region.imageSubresource.layerCount = 1;
            region.bufferOffset = start;
            for (unsigned mip = 1; mip < 10; ++mip) {
                unsigned size = 512u >> mip;
                region.imageSubresource.mipLevel = mip;
                region.imageExtent = {size, size, 1};
                vkCmdCopyImageToBuffer(cmd, image.handle, copyFrom.layout, copy.handle, 1, &region);
                region.bufferOffset += size * size * 4;
            }
        }
        gpu.finish(cmd);
        auto *bytes = static_cast<const uint8_t *>(copy.ptr);
        if (fjords && std::memcmp(bytes + start, heath.data(), heath.size())) {
            throw std::runtime_error("Incorrect heath data below the drainage table");
        }
        for (unsigned i = 0; i < expected.size(); ++i) {
            if (std::memcmp(bytes + i * base, expected[i], base)) {
                throw std::runtime_error("Incorrect material layer");
            }
        }
    }
    std::puts("Nine layouts verified, every base texel and heath mip matches");
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
