#include "camera_pipeline.hpp"
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace fly;

namespace {
constexpr size_t stride = 1024;

void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

bool bgraSupported(VkPhysicalDevice device) {
    VkPhysicalDeviceFeatures available{};
    vkGetPhysicalDeviceFeatures(device, &available);
    if (!available.shaderStorageImageReadWithoutFormat ||
        !available.shaderStorageImageWriteWithoutFormat) {
        return false;
    }
    for (auto format : {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_B8G8R8A8_UNORM}) {
        VkFormatProperties3 props{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_3};
        VkFormatProperties2 info{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2, &props};
        vkGetPhysicalDeviceFormatProperties2(device, format, &info);
        constexpr auto required = VK_FORMAT_FEATURE_2_STORAGE_READ_WITHOUT_FORMAT_BIT |
                                  VK_FORMAT_FEATURE_2_STORAGE_WRITE_WITHOUT_FORMAT_BIT |
                                  VK_FORMAT_FEATURE_2_STORAGE_IMAGE_BIT |
                                  VK_FORMAT_FEATURE_2_TRANSFER_SRC_BIT;
        if ((props.optimalTilingFeatures & required) != required) {
            return false;
        }
    }
    return true;
}

void input(VkCommandBuffer cmd, Image &hdr, Buffer &stage, unsigned tick) {
    auto extent = hdr.extent;
    size_t pixels = size_t(extent.width) * extent.height;
    auto *dst = static_cast<_Float16 *>(stage.ptr);
    for (size_t i = 0; i < pixels; ++i) {
        unsigned x = i % extent.width, y = i / extent.width;
        *dst++ = _Float16(((x + tick * 3u) % 97u) / 512.f);
        *dst++ = _Float16(((x * 19u + y) % 73u) / 1024.f);
        *dst++ = _Float16(((y + tick * 2u) % 79u) / 4096.f);
        *dst++ = _Float16(x == tick ? -65504.f : (x < 19u ? -20.f : (y < 27u ? 65000.f : 50.f)));
    }
    hdr.transition(cmd, copyTo);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {extent.width, extent.height, 1};
    vkCmdCopyBufferToImage(cmd, stage.handle, hdr.handle, copyTo.layout, 1, &copy);
    hdr.transition(cmd, sampled);
}

// An ordinary storage image stands in for a borrowed display view. Its previous
// use was a readback. A real swapchain image instead follows an acquisition wait.
VkImageMemoryBarrier2 prepare(const Image &image) {
    VkImageMemoryBarrier2 begin{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    begin.srcStageMask = image.use.stage;
    begin.srcAccessMask = image.use.access;
    begin.oldLayout = image.use.layout;
    begin.dstStageMask = storeOnly.stage;
    begin.dstAccessMask = storeOnly.access;
    begin.newLayout = storeOnly.layout;
    begin.srcQueueFamilyIndex = begin.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    begin.image = image.handle;
    begin.subresourceRange = image.range;
    return begin;
}

using Bytes = std::vector<uint8_t>;

Bytes run(const Gpu &gpu, bool serial, bool glasses, VkExtent2D extent, unsigned iterations) {
    const size_t pixels = size_t(extent.width) * extent.height;
    const size_t bytes = pixels * 4;
    const auto format = gpu.nativeBgra ? VK_FORMAT_B8G8R8A8_UNORM : VK_FORMAT_R8G8B8A8_UNORM;
    constexpr auto outputUsage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
    CameraPipeline imager;
    auto &hdr = imager.hdr;
    auto &fallback = imager.final;
    Image target[framesInFlight];
    hdr.create(gpu, extent, VK_FORMAT_R16G16B16A16_SFLOAT,
               VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    fallback.create(gpu, extent, VK_FORMAT_R8G8B8A8_UNORM, outputUsage);
    Buffer uniforms, stage[framesInFlight], read[framesInFlight];
    uniforms.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    std::memset(uniforms.ptr, 0, uniforms.size);
    for (uint32_t slot = 0; slot < framesInFlight; ++slot) {
        target[slot].create(gpu, extent, format, outputUsage);
        stage[slot].create(gpu, pixels * 8, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
        read[slot].create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    Pass display;
    display.compute(gpu, gpu.nativeBgra ? "print.native.comp" : "print.comp",
                    {uniform(uniforms, stride), texture(hdr, gpu.linear), output(fallback)});
    auto &optics = imager.optics;
    imager.createOptics(gpu);
    Bytes outputBytes(iterations * bytes);
    VkImageMemoryBarrier2 begins[framesInFlight]{};
    Frames queue; // Must drain before any referenced image, buffer or pass is destroyed.
    queue.create(gpu, !serial);
    unsigned direct = 0, meter = 0, resolve = 0;
    auto collect = [&](unsigned tick, Frame &frame) {
        const auto *src = static_cast<const uint8_t *>(read[frame.index].ptr);
        auto *dst = outputBytes.data() + tick * bytes;
        std::memcpy(dst, src, bytes);
        for (size_t i = 0; i < bytes; i += 4) {
            if (gpu.nativeBgra && frame.screen.direct) {
                std::swap(dst[i], dst[i + 2]);
            }
            require(dst[i + 3] == 255, "Expected opaque output including odd edges");
        }
    };
    for (unsigned tick = 0; tick < iterations; ++tick) {
        const unsigned slot = tick % framesInFlight;
        auto &frame = queue.slots[slot];
        frame.wait();
        if (tick >= framesInFlight) {
            collect(tick - framesInFlight, frame);
        }
        auto cmd = frame.begin();
        input(cmd, hdr, stage[slot], tick);
        const bool temporal = (tick % 11) < 8;
        const bool automatic = (tick % 13) < 9;
        const double seconds = tick / 180.;
        Camera camera;
        camera.eye.x = tick * .04;
        const Light light{orientation(rad(170), rad(26)).forward, 6 + tick * .13};
        if (temporal) {
            camera = optics.sampling.advance(extent, camera, {}, light, seconds);
        } else {
            optics.sampling.reset();
        }
        SkyFrame source{camera.lens(double(extent.width) / extent.height),
                        pack(light.sun, .1),
                        {.5f, .4f, .35f, 0},
                        {.05f, .07f, .09f, float(light.exposure)}};
        optics.expose(slot, source, {.automatic = automatic, .glasses = glasses}, seconds);
        std::memcpy(static_cast<char *>(uniforms.ptr) + slot * stride, &source, sizeof source);
        auto &destination = target[slot];
        auto &begin = begins[slot];
        begin = prepare(destination);
        const bool capture = serial || tick % 5 == 2;
        const bool scaled = tick % 7 == 4;
        auto size = extent;
        size.height += scaled;
        frame.screen = {&begin, capture ? VK_NULL_HANDLE : destination.view, size, false};
        const auto lens = tick / 11 == 1 ? Projection::rectified : Projection::wide;
        imager.resolve(cmd, slot, temporal, glasses, display, &frame, lens);
        require(imager.predicting == (glasses && temporal), "Incorrect prediction state");
        if (frame.queries) {
            const auto &r = frame.report;
            require(r.count == 1u + automatic &&
                        (std::string_view(r.names[0]) == "meter") == automatic,
                    "Unexpected meter pass state");
        }
        meter += automatic;
        resolve += temporal;
        require(frame.screen.direct == (!capture && !scaled), "Incorrect direct display routing");
        direct += frame.screen.direct;
        if (frame.screen.direct) {
            destination.use = storeOnly;
        }
        (frame.screen.direct ? destination : fallback).readback(cmd, read[slot]);
        frame.mark("output");
        frame.submit();
        if (serial) {
            frame.wait();
        }
    }
    queue.drain();
    for (unsigned tick = iterations - framesInFlight; tick < iterations; ++tick) {
        collect(tick, queue.slots[tick % framesInFlight]);
    }
    require(std::memcmp(outputBytes.data(), outputBytes.data() + bytes, bytes) != 0,
            "Expected frame-varying input");
    std::printf("%s %s %s, %u frames, %u direct, %u resolved, %u metered\n",
                gpu.nativeBgra ? "BGRA" : "RGBA", serial ? "serial" : "pipelined",
                glasses ? "F4" : "regular", iterations, direct, resolve, meter);
    return outputBytes;
}

void compare(const Bytes &reference, const Bytes &test, size_t bytes) {
    for (size_t i = 0; i < reference.size(); ++i) {
        if (reference[i] != test[i]) {
            std::fprintf(stderr, "mismatch frame %zu pixel %zu channel %zu: %u vs %u\n", i / bytes,
                         (i % bytes) / 4, i % 4, reference[i], test[i]);
            throw std::runtime_error("Display output differs from serialized RGBA");
        }
    }
    std::printf("%zu bytes match serialized RGBA\n", reference.size());
}
} // namespace

int main() try {
    Gpu gpu;
    gpu.open();
    Gpu native;
    if (bgraSupported(gpu.physical)) {
        // Opt into formatless read/write features only on the same supported
        // physical device. No desktop or real swapchain is involved.
        native.nativeBgra = true;
        native.open();
        require(native.nativeBgra && native.properties.deviceID == gpu.properties.deviceID &&
                    native.properties.vendorID == gpu.properties.vendorID,
                "Unexpected device for native BGRA");
    } else {
        std::puts("BGRA skipped because device lacks formatless image support");
    }
    auto check = [&](VkExtent2D size, unsigned count, bool glasses) {
        std::printf("%u × %u\n", size.width, size.height);
        const auto reference = run(gpu, true, glasses, size, count);
        compare(reference, run(gpu, false, glasses, size, count), reference.size() / count);
        if (native.nativeBgra) {
            compare(reference, run(native, false, glasses, size, count), reference.size() / count);
        }
    };
    check({137, 83}, 32, false);
    check({137, 83}, 32, true);
    check({1920, 1080}, 8, true); // Guide quads aligned with history tiles.
    check({267, 1083}, 8, true);  // Resample the recording onto a taller display.
    return 0;
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
