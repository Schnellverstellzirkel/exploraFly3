#include "resident_lakes.hpp"
#include "contact.lakes.hpp"
#include <cstring>
#include <memory>

namespace fly::resident {
void Blocks::plan(int w, int h, std::span<const Run> runs, int tw, int th) {
    tileWidth = tw;
    tileHeight = th;
    stride = (w + tw - 1) / tw;
    rows = (h + th - 1) / th;
    mapping.assign(stride * rows, 0);
    copies.clear();
    bytes = 0;
    for (auto [y, left, right] : runs) {
        int start = std::max(left - 2, 0) / tw, end = std::min(right + 1, w - 1) / tw;
        int final = std::min(y + 2, h - 1) / th;
        for (int j = std::max(y - 2, 0) / th; j <= final; ++j) {
            std::fill(mapping.begin() + j * stride + start, mapping.begin() + j * stride + end + 1,
                      1);
        }
    }
    // Merge adjacent wet tiles horizontally. The 5-tap footprint of each
    // span is entirely within one of these strips in every affected row.
    for (int j = 0; j < rows; ++j) {
        auto map = mapping.data() + j * stride;
        for (int i = 0; i < stride;) {
            if (!map[i]) {
                ++i;
                continue;
            }
            int first = i;
            do {
                map[i++] = int(copies.size());
            } while (i < stride && map[i]);
            VkBufferImageCopy copy{};
            copy.bufferOffset = bytes;
            copy.bufferRowLength = (i - first) * tw;
            copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            copy.imageOffset = {first * tw, j * th, 0};
            copy.imageExtent = {uint32_t(std::min(w, i * tw) - first * tw),
                                uint32_t(std::min(h - j * th, th)), 1};
            bytes += size_t(copy.bufferRowLength) * copy.imageExtent.height;
            copies.push_back(copy);
        }
    }
}

void Blocks::render(uint8_t *dst, int h, std::span<const Run> runs) const {
    std::memset(dst, 0, bytes);
    for (auto [y, left, right] : runs) {
        for (int j = std::max(-2, -y); j <= std::min(2, h - 1 - y); ++j) {
            int tile = (y + j) / tileHeight * stride + left / tileWidth;
            const auto &copy = copies[mapping[tile]];
            auto row =
                dst + copy.bufferOffset + size_t(y + j - copy.imageOffset.y) * copy.bufferRowLength;
            addRun(row, int(copy.imageExtent.width), left - copy.imageOffset.x,
                   right - copy.imageOffset.x, j);
        }
    }
}

void Blocks::upload(const Gpu &gpu, Image &image, VkExtent2D dims, std::span<const Run> runs,
                    VkImageUsageFlags extra) const {
    image.create(gpu, dims, VK_FORMAT_R8_UNORM,
                 VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | extra);
    Buffer stage;
    if (bytes) {
        stage.create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
        // Accumulation reads its target. A cacheable heap is necessary for good performance.
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(gpu.device, stage.handle, &req);
        VkPhysicalDeviceMemoryProperties mem;
        vkGetPhysicalDeviceMemoryProperties(gpu.physical, &mem);
        auto type = gpu.memoryType(req.memoryTypeBits,
                                   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                   VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        if (mem.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT) {
            render(static_cast<uint8_t *>(stage.ptr), dims.height, runs);
        } else {
            auto tmp = std::make_unique_for_overwrite<uint8_t[]>(bytes);
            render(tmp.get(), dims.height, runs);
            std::memcpy(stage.ptr, tmp.get(), bytes);
        }
    }
    auto cmd = gpu.begin();
    image.transition(cmd, copyTo);
    const VkClearColorValue zero{};
    vkCmdClearColorImage(cmd, image.handle, copyTo.layout, &zero, 1, &image.range);
    if (bytes) {
        image.transition(cmd, copyTo);
        vkCmdCopyBufferToImage(cmd, stage.handle, image.handle, copyTo.layout,
                               uint32_t(copies.size()), copies.data());
    }
    image.transition(cmd, sampled);
    gpu.finish(cmd);
}
} // namespace fly::resident

namespace fly {
void uploadLakes(const Gpu &gpu, Image &image, std::vector<Lake> &lakes, const Terrain &field,
                 ContactLakes *guard) {
    resident::Runs runs;
    runs.find(field, lakes);
    if (guard) {
        guard->assign(field, runs.spans);
    }
    resident::Blocks blocks;
    blocks.plan(field.width, field.height, runs.spans, 64, 32);
    blocks.upload(gpu, image, {uint32_t(field.width), uint32_t(field.height)}, runs.spans);
}
} // namespace fly
