#pragma once
#include "renderer.hpp"

namespace fly::research {
struct Radiance {
    Buffer raw;
    Pass pass;
    VkExtent2D dims{};

    void create(const Gpu &gpu, const Image &hdr) {
        dims = hdr.extent;
        raw.create(gpu, sizeof(F4) * dims.width * dims.height, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                   true);
        pass.compute(gpu, "radiance.comp", {texture(hdr, gpu.linear), storage(raw)});
    }

    void read(VkCommandBuffer cmd) {
        pass.bind(cmd, 0);
        vkCmdDispatch(cmd, (dims.width + 7) / 8, (dims.height + 7) / 8, 1);
        VkMemoryBarrier2 toHost{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        toHost.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        toHost.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        toHost.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        toHost.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo transfer{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        transfer.memoryBarrierCount = 1;
        transfer.pMemoryBarriers = &toHost;
        vkCmdPipelineBarrier2(cmd, &transfer);
    }

    std::span<const F4> values() const {
        return {static_cast<const F4 *>(raw.ptr), dims.width * dims.height};
    }
};
} // namespace fly::research
