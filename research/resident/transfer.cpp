#include "frames.hpp"
#include "terrain.hpp"
#include "stamp.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
using namespace fly;

namespace {
bool requestHost{}, hostAvailable{}, inspect{};
constexpr auto format = VK_FORMAT_R16_UNORM;

bool hostReady(const Gpu &gpu, VkImageUsageFlags flags) {
    if (!hostAvailable) {
        return false;
    }
    VkFormatProperties3 props{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_3};
    VkFormatProperties2 f{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2, &props};
    vkGetPhysicalDeviceFormatProperties2(gpu.physical, format, &f);
    if (!(props.optimalTilingFeatures & VK_FORMAT_FEATURE_2_HOST_IMAGE_TRANSFER_BIT_EXT)) {
        return false;
    }
    VkPhysicalDeviceHostImageCopyPropertiesEXT h{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_HOST_IMAGE_COPY_PROPERTIES_EXT};
    VkPhysicalDeviceProperties2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &h};
    vkGetPhysicalDeviceProperties2(gpu.physical, &p);
    std::vector<VkImageLayout> supported(h.copyDstLayoutCount);
    h.pCopyDstLayouts = supported.data();
    vkGetPhysicalDeviceProperties2(gpu.physical, &p);
    if (std::find(supported.begin(), supported.end(), sampled.layout) == supported.end()) {
        return false;
    }
    VkPhysicalDeviceImageFormatInfo2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2};
    info.format = format;
    info.type = VK_IMAGE_TYPE_2D;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = flags;
    VkHostImageCopyDevicePerformanceQueryEXT perf{
        VK_STRUCTURE_TYPE_HOST_IMAGE_COPY_DEVICE_PERFORMANCE_QUERY_EXT};
    VkImageFormatProperties2 image{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2, &perf};
    VK_TRY(vkGetPhysicalDeviceImageFormatProperties2(gpu.physical, &info, &image));
    std::fprintf(stderr, "Host copy · optimal=%u identical=%u\n", perf.optimalDeviceAccess,
                 perf.identicalMemoryLayout);
    return true;
}

void direct(const Gpu &gpu, Image &target, VkExtent2D dims, const uint16_t *src,
            VkImageUsageFlags usage) {
    auto transition = reinterpret_cast<PFN_vkTransitionImageLayoutEXT>(
        vkGetDeviceProcAddr(gpu.device, "vkTransitionImageLayoutEXT"));
    auto copy = reinterpret_cast<PFN_vkCopyMemoryToImageEXT>(
        vkGetDeviceProcAddr(gpu.device, "vkCopyMemoryToImageEXT"));
    if (!transition || !copy) {
        throw std::runtime_error("Missing host copy commands");
    }
    target.create(gpu, dims, format, usage | VK_IMAGE_USAGE_HOST_TRANSFER_BIT_EXT);
    VkHostImageLayoutTransitionInfoEXT layout{
        VK_STRUCTURE_TYPE_HOST_IMAGE_LAYOUT_TRANSITION_INFO_EXT};
    layout.image = target.handle;
    layout.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    layout.newLayout = sampled.layout;
    layout.subresourceRange = target.range;
    VK_TRY(transition(gpu.device, 1, &layout));
    VkMemoryToImageCopyEXT region{VK_STRUCTURE_TYPE_MEMORY_TO_IMAGE_COPY_EXT};
    region.pHostPointer = src;
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {dims.width, dims.height, 1};
    VkCopyMemoryToImageInfoEXT info{VK_STRUCTURE_TYPE_COPY_MEMORY_TO_IMAGE_INFO_EXT};
    info.dstImage = target.handle;
    info.dstImageLayout = sampled.layout;
    info.regionCount = 1;
    info.pRegions = &region;
    VK_TRY(copy(gpu.device, &info));
    target.use = sampled;
}

void staged(const Gpu &gpu, Image &image, VkExtent2D dims, const uint16_t *src,
            VkImageUsageFlags usage, unsigned slots, unsigned mib) {
    image.create(gpu, dims, format, usage | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const uint32_t stride = dims.width * 2;
    uint32_t rows = std::min(dims.height, std::max(1u, mib * 1048576u / stride));
    VkDeviceSize span = rows * stride;
    Buffer stage;
    stage.create(gpu, span * slots, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    Frame frames[2];
    for (uint32_t i = 0; i < slots; ++i) {
        frames[i].create(gpu, i, false);
    }
    for (uint32_t y = 0; y < dims.height; y += rows) {
        auto slot = (y / rows) % slots;
        auto &fence = frames[slot];
        fence.wait();
        uint32_t count = std::min(rows, dims.height - y);
        std::memcpy(static_cast<uint8_t *>(stage.ptr) + slot * span, src + size_t(y) * dims.width,
                    count * stride);
        auto cmd = fence.begin();
        if (!y) {
            image.transition(cmd, copyTo);
        }
        VkBufferImageCopy region{};
        region.bufferOffset = slot * span;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset.y = int(y);
        region.imageExtent = {dims.width, count, 1};
        vkCmdCopyBufferToImage(cmd, stage.handle, image.handle, copyTo.layout, 1, &region);
        if (y + count == dims.height) {
            image.transition(cmd, sampled);
        }
        fence.submit();
    }
    for (auto &f : frames) {
        f.wait();
    }
}

void compare(const Gpu &gpu, Image &image, const std::vector<uint16_t> &data) {
    // Limit readback to a few MiB at a time even for a complete atlas.
    Buffer copy;
    constexpr uint32_t block = 128;
    const auto dims = image.extent;
    copy.create(gpu, 2ull * dims.width * block, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    for (uint32_t y = 0; y < dims.height; y += block) {
        auto cmd = gpu.begin();
        if (!y) {
            image.transition(cmd, copyFrom);
        }
        uint32_t count = std::min(block, dims.height - y);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset.y = int(y);
        region.imageExtent = {dims.width, count, 1};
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
        if (std::memcmp(copy.ptr, data.data() + size_t(y) * dims.width,
                        2ull * count * dims.width)) {
            throw std::runtime_error("Height upload changed texels");
        }
    }
    std::fprintf(stderr, "%zu exact R16 pixels\n", data.size());
}
} // namespace

extern "C" VkResult __real_vkCreateDevice(VkPhysicalDevice, const VkDeviceCreateInfo *,
                                          const VkAllocationCallbacks *, VkDevice *);

extern "C" VkResult __wrap_vkCreateDevice(VkPhysicalDevice dev, const VkDeviceCreateInfo *src,
                                          const VkAllocationCallbacks *a, VkDevice *out) {
    if (requestHost) {
        uint32_t n = 0;
        VK_TRY(vkEnumerateDeviceExtensionProperties(dev, nullptr, &n, nullptr));
        std::vector<VkExtensionProperties> exts(n);
        VK_TRY(vkEnumerateDeviceExtensionProperties(dev, nullptr, &n, exts.data()));
        constexpr auto name = VK_EXT_HOST_IMAGE_COPY_EXTENSION_NAME;
        if (std::any_of(exts.begin(), exts.end(),
                        [&](const auto &e) { return !std::strcmp(e.extensionName, name); })) {
            VkPhysicalDeviceHostImageCopyFeaturesEXT host{
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_HOST_IMAGE_COPY_FEATURES_EXT};
            VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &host};
            vkGetPhysicalDeviceFeatures2(dev, &features);
            if (host.hostImageCopy) {
                VkDeviceCreateInfo info = *src;
                std::vector<const char *> names;
                for (uint32_t i = 0; i < info.enabledExtensionCount; ++i) {
                    names.push_back(info.ppEnabledExtensionNames[i]);
                }
                names.push_back(name);
                info.enabledExtensionCount = names.size();
                info.ppEnabledExtensionNames = names.data();
                host.pNext = const_cast<void *>(info.pNext);
                info.pNext = &host;
                hostAvailable = true;
                return __real_vkCreateDevice(dev, &info, a, out);
            }
        }
    }
    return __real_vkCreateDevice(dev, src, a, out);
}

int main(int argc, char **argv) try {
    if (argc < 6) {
        std::fprintf(stderr, "usage: resident-transfer MODE MIB REPEATS COLUMNS FILE...\n");
        return 2;
    }
    int mode = std::atoi(argv[1]), mib = std::atoi(argv[2]), repeats = std::atoi(argv[3]);
    if (mode < 0 || mode > 4 || mib < 1 || mib > 128 || repeats < 0) {
        return 2;
    }
    inspect = !repeats;
    requestHost = mode >= 3;
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.load({argv + 5, size_t(argc - 5)}, std::atoi(argv[4]));
    auto dims = VkExtent2D{uint32_t(field.width), uint32_t(field.height)};
    VkImageUsageFlags flags =
        VK_IMAGE_USAGE_SAMPLED_BIT | (inspect ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0);
    bool available = hostReady(gpu, flags | VK_IMAGE_USAGE_HOST_TRANSFER_BIT_EXT);
    auto trial = [&](int technique, int m) {
        if (technique == 3 && !available) {
            return;
        }
        Image image;
        resident_lab::Mark stamp;
        if (technique == 3) {
            direct(gpu, image, dims, field.values.data(), flags);
        } else if (technique == 0) {
            image.upload(gpu, dims, format, field.values.data(), 2 * field.values.size());
        } else {
            staged(gpu, image, dims, field.values.data(), flags, technique, m);
        }
        char name[64];
        std::snprintf(name, sizeof(name), "method%d-%d", technique, m);
        stamp.elapsed(name);
        if (inspect && technique) {
            compare(gpu, image, field.values);
        }
    };
    for (int r = 0; r < std::max(1, repeats); ++r) {
        if (mode == 4) {
            for (int i = 0; i < 4; ++i) {
                int technique = (i + r) % 4;
                if (!technique || technique == 3) {
                    trial(technique, 0);
                } else {
                    for (auto m : {2, 8}) {
                        trial(technique, m);
                    }
                }
            }
        } else {
            trial(mode, mib);
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 3;
}
