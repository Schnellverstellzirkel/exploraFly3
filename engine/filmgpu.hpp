#pragma once
#include "pass.hpp"
#include <stdexcept>

namespace fly {
// Optional MP4 encoder input. Call create once after Renderer::create. Record
// immediately after the offscreen display pass. Wait on this slot's fence
// before reading pixels(), then send it to Film with FilmOptions::nv12 set.
class FilmNV12 {
    Image *source{};
    VkDeviceSize stride{};
    Buffer mapped;
    Pass convert;

  public:
    void create(const Gpu &gpu, Image &display) {
        const auto [width, height] = display.extent;
        if (!width || !height || width % 4 || height % 2 ||
            display.format != VK_FORMAT_R8G8B8A8_UNORM || source) {
            throw std::invalid_argument("NV12 needs an RGBA8 display in 4 by 2 blocks");
        }
        const auto &limits = gpu.properties.limits;
        auto align = limits.minStorageBufferOffsetAlignment;
        stride = (3ull * width * height / 2 + align - 1) & ~(align - 1);
        if (stride > limits.maxStorageBufferRange) {
            throw std::invalid_argument("NV12 readback exceeds device storage limit");
        }
        source = &display;
        mapped.create(gpu, framesInFlight * stride, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        convert.compute(gpu, "film.comp", {output(display), storage(mapped, stride)});
    }

    void record(VkCommandBuffer cmd, uint32_t slot) const {
        if (!source || slot >= framesInFlight) {
            throw std::invalid_argument("Invalid NV12 capture slot");
        }
        source->transition(cmd, {VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                 VK_ACCESS_2_SHADER_STORAGE_READ_BIT});
        convert.bind(cmd, slot);
        auto [width, height] = source->extent;
        vkCmdDispatch(cmd, (width + 127) / 128, (height + 7) / 8, 1);
        VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(cmd, &dep);
    }

    const uint8_t *pixels(uint32_t slot) const {
        if (!mapped.ptr || slot >= framesInFlight) {
            throw std::invalid_argument("Invalid NV12 readback slot");
        }
        return static_cast<const uint8_t *>(mapped.ptr) + slot * stride;
    }
};
} // namespace fly
