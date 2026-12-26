#pragma once
#include "gpu.hpp"

namespace fly {
// Order reuse of just the bytes bound to a frame slot. A host fence protects
// CPU access and command buffer reset. Device dependencies stay in the queue.
inline void bufferDependency(VkCommandBuffer cmd, const Buffer &buffer, VkDeviceSize offset,
                             VkDeviceSize size, VkPipelineStageFlags2 from, VkAccessFlags2 writes,
                             VkPipelineStageFlags2 to, VkAccessFlags2 access) {
    VkBufferMemoryBarrier2 b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
    b.srcStageMask = from;
    b.srcAccessMask = writes;
    b.dstStageMask = to;
    b.dstAccessMask = access;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.buffer = buffer.handle;
    b.offset = offset;
    b.size = size;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.bufferMemoryBarrierCount = 1;
    d.pBufferMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
}

// vkCmdUpdateBuffer seeds an indirect stream. Both copy and clear are
// transfer operations in sync2. Layer revisions classify updates differently.
constexpr auto updateStages = VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_CLEAR_BIT;
} // namespace fly
