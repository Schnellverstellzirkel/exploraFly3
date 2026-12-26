#include "mount.hpp"
#include "renderer.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
constexpr VkExtent2D extent{321, 181};
constexpr size_t bytes = extent.width * extent.height * 4;
constexpr unsigned iterations = 24;
unsigned peakSamplers{}, peakStorage{}, peakBindings{};

Scene setup(unsigned tick) {
    Scene scene;
    scene.time = tick / 180.;
    scene.sensor.automatic = tick >= 3 && tick < 22;
    scene.temporal = tick != 0 && tick != 6 && tick != 14 && tick != 19;
    scene.surfaceMask = tick == 4 || tick == 16;
    scene.weather.cover = tick < 4 || tick >= 21 ? 0. : .38;
    scene.light.sun = orientation(rad(tick < 14 ? 135 : 176), rad(24)).forward;
    scene.density = 128;
    const auto axes = orientation(rad(113), rad(-3), rad(.1 * tick));
    const auto altitude = tick < 4 || tick >= 21 ? 700. : 59.;
    const Point centre{-4400. + tick * .3, 9230. - tick * .12, altitude};
    auto &craft = scene.aircraft;
    craft.visible = tick >= 2 && tick < 21;
    craft.cockpit = tick >= 9 && tick < 15;
    craft.centre = centre;
    craft.axes = axes;
    craft.speed = 84.;
    craft.rpm = 960.;
    craft.frontAngle = rad(32. * tick);
    craft.rearAngle = rad(42. - 32. * tick);
    craft.altitude = altitude;
    if (craft.cockpit) {
        scene.camera = mount(Mount::cockpit).camera(craft, rad(63));
    } else if (tick >= 15 && tick < 21) {
        scene.camera = mount(Mount::fin).camera(craft, rad(69));
    } else {
        scene.camera = {centre - axes.forward * 23., axes, rad(58)};
    }
    return scene;
}

using Bytes = std::vector<uint8_t>;

Bytes run(const Gpu &gpu, Renderer &renderer, const Terrain &field, bool serial) {
    Bytes out(iterations * bytes);
    Buffer copy[framesInFlight];
    for (auto &buffer : copy) {
        buffer.create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    Frames queue;
    queue.create(gpu, !serial);
    unsigned peakMarks = 0;
    auto collect = [&](unsigned tick, Frame &frame) {
        auto *dst = out.data() + tick * bytes;
        std::memcpy(dst, copy[frame.index].ptr, bytes);
        peakMarks = std::max(peakMarks, frame.report.count);
        const bool mask = setup(tick).surfaceMask;
        for (size_t i = 0; i < bytes; i += 4) {
            if (dst[i + 3] != 255) {
                throw std::runtime_error("Unwritten or translucent output");
            }
            if (mask && (dst[i] + dst[i + 1] + dst[i + 2] != 255 ||
                         std::max({dst[i], dst[i + 1], dst[i + 2]}) != 255)) {
                throw std::runtime_error("Mask bypass did not preserve a primary label");
            }
        }
    };
    for (unsigned tick = 0; tick < iterations; ++tick) {
        auto &frame = queue.slots[tick % framesInFlight];
        frame.wait();
        if (tick >= framesInFlight) {
            collect(tick - framesInFlight, frame);
        }
        auto cmd = frame.begin();
        renderer.record(cmd, frame.index, field, setup(tick), serial ? nullptr : &frame);
        renderer.final.readback(cmd, copy[frame.index]);
        frame.submit();
        if (serial) {
            frame.wait();
        }
    }
    queue.drain();
    for (unsigned tick = iterations - framesInFlight; tick < iterations; ++tick) {
        collect(tick, queue.slots[tick % framesInFlight]);
    }
    std::printf("%s sequence, %u frames, peak %u of %d marks\n",
                serial ? "serial" : "two in flight", iterations, peakMarks, maxMarks);
    return out;
}
} // namespace

// Observe the application's layout requests to count descriptor budget. No
// Vulkan calls are modified, and the layer still sees each original request.
extern "C" VkResult __real_vkCreateDescriptorSetLayout(VkDevice,
                                                       const VkDescriptorSetLayoutCreateInfo *,
                                                       const VkAllocationCallbacks *,
                                                       VkDescriptorSetLayout *);

extern "C" VkResult __wrap_vkCreateDescriptorSetLayout(VkDevice device,
                                                       const VkDescriptorSetLayoutCreateInfo *info,
                                                       const VkAllocationCallbacks *allocator,
                                                       VkDescriptorSetLayout *layout) {
    peakBindings = std::max(peakBindings, info->bindingCount);
    for (auto stage :
         {VK_SHADER_STAGE_COMPUTE_BIT, VK_SHADER_STAGE_VERTEX_BIT, VK_SHADER_STAGE_FRAGMENT_BIT}) {
        unsigned samplers = 0, storageImages = 0;
        for (uint32_t i = 0; i < info->bindingCount; ++i) {
            const auto &binding = info->pBindings[i];
            if (!(binding.stageFlags & stage)) {
                continue;
            }
            if (binding.descriptorType == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER) {
                samplers += binding.descriptorCount;
            }
            if (binding.descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE) {
                storageImages += binding.descriptorCount;
            }
        }
        peakSamplers = std::max(peakSamplers, samplers);
        peakStorage = std::max(peakStorage, storageImages);
    }
    return __real_vkCreateDescriptorSetLayout(device, info, allocator, layout);
}

int main() try {
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, extent);
    std::printf("peak %u bindings per set, %u combined samplers, %u storage images per stage\n",
                peakBindings, peakSamplers, peakStorage);
    const auto reference = run(gpu, renderer, field, true);
    const auto result = run(gpu, renderer, field, false);
    size_t errors = 0;
    for (size_t i = 0; i < result.size(); ++i) {
        if (reference[i] != result[i]) {
            if (++errors <= 5) {
                std::fprintf(stderr, "frame %zu pixel %zu channel %zu: %u vs %u\n", i / bytes,
                             (i % bytes) / 4, i % 4, reference[i], result[i]);
            }
        }
    }
    std::printf("%zu of %zu bytes differ between serial and pipelined submissions\n", errors,
                result.size());
    return errors ? 2 : 0;
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
