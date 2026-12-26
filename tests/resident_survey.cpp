#include "survey.hpp"
#include "../research/resident/stamp.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

using namespace fly;

namespace {
bool fallback{}, verify{};

void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

void check(const Gpu &gpu, Image &image, const Survey &survey, int mask) {
    unsigned tiles = bool(mask & 1) + bool(mask & 2);
    unsigned width = mask ? gridSide : 1, height = mask ? gridSide * tiles : 1;
    require(image.extent.width == width && image.extent.height == height,
            "Incorrect survey extent");
    bool packed = image.format == VK_FORMAT_B4G4R4A4_UNORM_PACK16;
    require((!fallback && packed) || image.format == VK_FORMAT_R8G8B8A8_UNORM,
            "Wrong survey format");
    size_t bytes = size_t(width) * height * (packed ? 2 : 4);
    Buffer copy;
    copy.create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    image.transition(cmd, copyFrom);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {width, height, 1};
    vkCmdCopyImageToBuffer(cmd, image.handle, copyFrom.layout, copy.handle, 1, &region);
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
    gpu.finish(cmd);
    auto ptr = static_cast<const uint8_t *>(copy.ptr);
    if (!mask) {
        constexpr uint32_t zero{};
        require(!std::memcmp(ptr, &zero, bytes), "Invalid neutral cover");
    }
    for (unsigned j = 0; j < survey.cells.size(); ++j) {
        const auto &data = survey.cells[j];
        require(data.size() == ((mask & (1 << j)) ? gridArea : 0), "Invalid CPU survey");
        if (data.empty()) {
            continue;
        }
        if (packed) {
            require(!std::memcmp(ptr, data.data(), data.size() * 2), "Wrong packed survey bytes");
            ptr += data.size() * 2;
        } else {
            for (auto v : data) {
                unsigned red = (v >> 4) & 15, green = (v >> 8) & 15, blue = v >> 12, alpha = v & 15;
                require(ptr[0] == red * 17 && ptr[1] == green * 17 && ptr[2] == blue * 17 &&
                            ptr[3] == alpha * 17,
                        "Wrong expanded survey bytes");
                ptr += 4;
            }
        }
    }
    std::printf("verified %u × %u · %zu exact GPU bytes · %s\n", width, height, bytes,
                packed ? "B4G4R4A4" : "RGBA8");
}

void trial(const Gpu &gpu, int mask, bool expand) {
    // Duplicate regions, reversed order. CPU cells keep stable tile IDs.
    Terrain t;
    t.width = t.height = 2 * gridSide;
    for (int j = 0; j < 2; ++j) {
        t.regions.set(0, j, mask & 2 ? Region::olden : Region::dunes);
        t.regions.set(1, j, mask & 1 ? Region::fjord : Region::sea);
    }
    Survey survey;
    resident_lab::Mark clock;
    survey.read(t);
    clock.elapsed("read");
    Image image;
    fallback = expand;
    survey.upload(gpu, image);
    clock.elapsed(image.format == VK_FORMAT_B4G4R4A4_UNORM_PACK16 ? "packed" : "expanded");
    if (verify) {
        const auto *a = survey.cells[0].data();
        const auto *b = survey.cells[1].data();
        survey.read(t);
        require(a == survey.cells[0].data() && b == survey.cells[1].data(), "Lost CPU cover");
        check(gpu, image, survey, mask);
    }
}
} // namespace

extern "C" VkResult __real_vkCreateImage(VkDevice, const VkImageCreateInfo *,
                                         const VkAllocationCallbacks *, VkImage *);

extern "C" VkResult __wrap_vkCreateImage(VkDevice device, const VkImageCreateInfo *src,
                                         const VkAllocationCallbacks *a, VkImage *out) {
    VkImageCreateInfo info = *src;
    if (verify) {
        info.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    }
    return __real_vkCreateImage(device, &info, a, out);
}

extern "C" void __real_vkGetPhysicalDeviceFormatProperties(VkPhysicalDevice, VkFormat,
                                                           VkFormatProperties *);

extern "C" void __wrap_vkGetPhysicalDeviceFormatProperties(VkPhysicalDevice gpu, VkFormat fmt,
                                                           VkFormatProperties *props) {
    __real_vkGetPhysicalDeviceFormatProperties(gpu, fmt, props);
    if (fallback && fmt == VK_FORMAT_B4G4R4A4_UNORM_PACK16) {
        props->optimalTilingFeatures = 0;
    }
}

int main(int argc, char **argv) try {
    Gpu gpu;
    gpu.open();
    verify = argc == 1;
    if (verify) {
        for (auto mode : {false, true}) {
            for (int mask = 0; mask <= 3; ++mask) {
                trial(gpu, mask, mode);
            }
        }
    } else {
        require(argc == 4, "usage: resident-survey [MASK FORCE_RGBA8 REPEATS]");
        for (int i = 0; i < std::atoi(argv[3]); ++i) {
            trial(gpu, std::atoi(argv[1]), std::atoi(argv[2]));
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 3;
}
