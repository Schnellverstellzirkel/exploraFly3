#include "frames.hpp"
#include <stdexcept>

namespace fly {
void Frames::create(const Gpu &gpu, bool timing) {
    for (uint32_t i = 0; i < framesInFlight; i++) {
        slots[i].create(gpu, i, timing);
    }
}

void Frames::drain() {
    for (auto &f : slots) {
        f.wait();
    }
}

void Frame::create(const Gpu &owner, uint32_t slot, bool timing) {
    gpu = &owner;
    index = slot;
    VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandPool = gpu->pool;
    alloc.commandBufferCount = 1;
    VK_TRY(vkAllocateCommandBuffers(gpu->device, &alloc, &cmd));
    VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VK_TRY(vkCreateFence(gpu->device, &fc, nullptr, &fence));
    if (timing && gpu->timerBits) {
        VkQueryPoolCreateInfo qc{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qc.queryType = VK_QUERY_TYPE_TIMESTAMP;
        qc.queryCount = maxMarks + 1;
        VK_TRY(vkCreateQueryPool(gpu->device, &qc, nullptr, &queries));
    }
}

Frame::~Frame() {
    if (!gpu) {
        return;
    }
    if (inFlight) {
        vkWaitForFences(gpu->device, 1, &fence, VK_TRUE, UINT64_MAX);
    }
    vkDestroyQueryPool(gpu->device, queries, nullptr);
    vkDestroyFence(gpu->device, fence, nullptr);
    if (cmd) {
        vkFreeCommandBuffers(gpu->device, gpu->pool, 1, &cmd);
    }
}

void Frame::wait() {
    if (!inFlight) {
        return;
    }
    VK_TRY(vkWaitForFences(gpu->device, 1, &fence, VK_TRUE, UINT64_MAX));
    inFlight = false;
    if (!queries) {
        return;
    }
    uint64_t ticks[maxMarks + 1]{};
    VK_TRY(vkGetQueryPoolResults(gpu->device, queries, 0, report.count + 1, sizeof ticks, ticks,
                                 sizeof(uint64_t), VK_QUERY_RESULT_64_BIT));
    double periodMs = gpu->properties.limits.timestampPeriod * 1e-6;
    auto mask = UINT64_MAX >> (64 - gpu->timerBits);
    for (uint32_t i = 0; i < report.count; i++) {
        report.ms[i] = double((ticks[i + 1] - ticks[i]) & mask) * periodMs;
    }
    report.total = double((ticks[report.count] - ticks[0]) & mask) * periodMs;
}

VkCommandBuffer Frame::begin() {
    if (inFlight) {
        throw std::runtime_error("Reusing busy frame");
    }
    VK_TRY(vkResetCommandBuffer(cmd, 0));
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_TRY(vkBeginCommandBuffer(cmd, &begin));
    report.count = 0;
    if (queries) {
        vkCmdResetQueryPool(cmd, queries, 0, maxMarks + 1);
        vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, queries, 0);
    }
    return cmd;
}

void Frame::mark(const char *label) {
    if (!queries) {
        return;
    }
    if (report.count == maxMarks) {
        throw std::runtime_error("Too many GPU timestamps");
    }
    report.names[report.count++] = label;
    vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, queries, report.count);
}

void Frame::submit(VkSemaphore acquired, VkSemaphore finished) {
    VK_TRY(vkEndCommandBuffer(cmd));
    VkCommandBufferSubmitInfo batch{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    batch.commandBuffer = cmd;
    VkSemaphoreSubmitInfo src{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO}, dst = src;
    src.semaphore = acquired;
    src.stageMask = screen.direct ? VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT
                                  : VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    dst.semaphore = finished;
    dst.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &batch;
    submit.waitSemaphoreInfoCount = acquired ? 1 : 0;
    submit.signalSemaphoreInfoCount = finished ? 1 : 0;
    submit.pWaitSemaphoreInfos = &src;
    submit.pSignalSemaphoreInfos = &dst;
    VK_TRY(vkResetFences(gpu->device, 1, &fence));
    VK_TRY(vkQueueSubmit2(gpu->queue, 1, &submit, fence));
    inFlight = true;
}

void prepareDisplay(VkCommandBuffer cmd, uint32_t slot, const Pass &pass, uint32_t binding,
                    Image &fallback, Frame *frame) {
    auto *target = frame ? &frame->screen : nullptr;
    bool direct = target && target->view && target->extent.width == fallback.extent.width &&
                  target->extent.height == fallback.extent.height;
    if (frame) {
        frame->screen.direct = direct;
    }
    // A capture or resize can follow a direct frame in the same slot. Restore
    // that descriptor to the offscreen output even if timing was switched off.
    VkDescriptorImageInfo image{VK_NULL_HANDLE, direct ? target->view : fallback.view,
                                storeOnly.layout};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = pass.sets[slot];
    write.dstBinding = binding;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    write.pImageInfo = &image;
    vkUpdateDescriptorSets(pass.device, 1, &write, 0, nullptr);
    if (direct) {
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d.imageMemoryBarrierCount = 1;
        d.pImageMemoryBarriers = target->begin;
        vkCmdPipelineBarrier2(cmd, &d);
    } else {
        fallback.transition(cmd, storeOnly);
    }
}
} // namespace fly
