#include "waves.hpp"

namespace fly::water {
namespace {
constexpr VkDeviceSize bytes = sizeof(F4) * bands * plane;

void memory(VkCommandBuffer cmd, VkAccessFlags2 source, VkAccessFlags2 target, bool host = false) {
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    b.srcAccessMask = source;
    b.dstStageMask = host ? VK_PIPELINE_STAGE_2_HOST_BIT : VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    b.dstAccessMask = target;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}
} // namespace

void Waves::create(const Gpu &gpu, const Spectrum &spectrum, bool inspect) {
    seed.upload(gpu, {N, N * bands}, VK_FORMAT_R32G32B32A32_SFLOAT, spectrum.modes.data(), bytes);
    rows.create(gpu, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    surface.create(gpu, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, inspect);
    first.compute(gpu, "waves_x.comp", {texture(seed, gpu.nearest), storage(rows)}, sizeof(float));
    last.compute(gpu, "waves_y.comp", {storage(rows), storage(surface)});
}

void Waves::transform(VkCommandBuffer cmd, double seconds, bool inspect) {
    float t = float(std::fmod(seconds, loop) / loop);
    memory(cmd, VK_ACCESS_2_SHADER_STORAGE_READ_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    first.bind(cmd, 0, &t);
    vkCmdDispatch(cmd, N, bands, 1);
    memory(cmd, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    last.bind(cmd, 0);
    vkCmdDispatch(cmd, N, bands, 1);
    memory(cmd, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
           inspect ? VK_ACCESS_2_HOST_READ_BIT : VK_ACCESS_2_SHADER_STORAGE_READ_BIT, inspect);
}
} // namespace fly::water

namespace fly::water {
void Filters::create(const Gpu &gpu, const Buffer &values) {
    map.create(gpu, {N, N}, VK_FORMAT_R16G16B16A16_SFLOAT,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                   VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
               levels, 1, bands);
    auto mip = [&](uint32_t i) { return targets[i].target(map, i); };
    reduce.compute(gpu, "wave_filter.comp",
                   {storage(values), mip(0), mip(1), mip(2), mip(3), mip(4)});
}

void Filters::update(VkCommandBuffer cmd) {
    map.transition(cmd, storeOnly);
    reduce.bind(cmd, 0);
    vkCmdDispatch(cmd, N / 16, N / 16, bands);
    map.transition(cmd, sampled);
}
} // namespace fly::water
