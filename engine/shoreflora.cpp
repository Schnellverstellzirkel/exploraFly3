#include "shoreflora.hpp"
#include "shoreflora_mesh.hpp"

namespace fly {
namespace {
constexpr VkDeviceSize groupStride = sizeof(shore::Group) * shore::maxGroups;
constexpr VkDeviceSize contactOffset = sizeof(VkDrawIndexedIndirectCommand);
constexpr VkDeviceSize indexOffset = offsetof(shore::Library, indices);
constexpr auto shaderAccess =
    VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;

void sync(VkCommandBuffer cmd, VkPipelineStageFlags2 from, VkAccessFlags2 writes,
          VkPipelineStageFlags2 to, VkAccessFlags2 reads) {
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = from;
    b.srcAccessMask = writes;
    b.dstStageMask = to;
    b.dstAccessMask = reads;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
}
} // namespace

void ShoreFlora::create(const Gpu &gpu, Binding scene, const Image &heights, const Image &lakeMask,
                        const Image &vegetation, const Image &rock, const Image &climate,
                        const Image &shadow, const Image &clouds, const Image &scatter,
                        const Image &through, const Image &depth, const Buffer &lanes) {
    auto library = shore::fractures();
    geometry.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    &library, indexOffset, library.indices.data(), sizeof library.indices);
    groups.create(gpu, groupStride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    stream.create(gpu, shore::streamStride * framesInFlight,
                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                      VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                  false);
    auto instances = storage(stream, shore::streamStride);
    auto sky = texture(clouds, gpu.repeat);
    place.compute(gpu, "shoreflora.comp",
                  {scene, instances, storage(groups, groupStride), texture(heights, gpu.linear),
                   texture(lakeMask, gpu.linear), texture(climate, gpu.linear),
                   texture(shadow, gpu.repeat), sky, slot(17, texture(vegetation, gpu.linear)),
                   slot(26, storage(lanes))},
                  sizeof(shore::Parameters));
    Raster shade{};
    shade.color = VK_FORMAT_R16G16B16A16_SFLOAT;
    stone.graphics(gpu, "shoreflora.vert", "shoreflora.frag", shade,
                   {scene, instances, storage(geometry), texture(scatter, gpu.linear),
                    texture(through, gpu.linear), sky, slot(7, texture(rock, gpu.repeat))},
                   sizeof(shore::Parameters));
    shade.cull = VK_CULL_MODE_NONE;
    shade.depth = VK_FORMAT_UNDEFINED;
    shade.writeDepth = false;
    shade.blend = true;
    contact.graphics(gpu, "shoreflora_contact.vert", "shoreflora_contact.frag", shade,
                     {scene, instances, storage(geometry), texture(depth, gpu.nearest)},
                     sizeof(shore::Parameters));
}

uint32_t ShoreFlora::prepare(VkCommandBuffer cmd, uint32_t frame, const Terrain &field,
                             const Tiles &tiles, const Camera &camera, VkExtent2D size,
                             double density) {
    auto jobs = static_cast<shore::Group *>(groups.ptr) + frame * shore::maxGroups;
    auto &count = counts[frame];
    count = shore::select(field, tiles, camera, size, density, params[frame],
                          std::span<shore::Group, shore::maxGroups>(jobs, shore::maxGroups));
    if (!count) {
        return 0;
    }
    // One ordinary indexed draw and one unindexed contact quad draw. Both
    // start at instance zero, independent of optional indirect features.
    const uint32_t commands[] = {shore::shapeIndices, 0, 0, 0, 0, 6, 0, 0, 0};
    static_assert(sizeof commands == contactOffset + sizeof(VkDrawIndirectCommand));
    vkCmdUpdateBuffer(cmd, stream.handle, frame * shore::streamStride, sizeof commands, commands);
    sync(cmd, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
         VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, shaderAccess);
    place.bind(cmd, frame, &params[frame]);
    vkCmdDispatch(cmd, count, 1, 1);
    return count;
}

void ShoreFlora::draw(VkCommandBuffer cmd, uint32_t frame, Image &hdr, Image &depth) const {
    if (!counts[frame]) {
        return;
    }
    sync(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_COPY_BIT,
         VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT,
         VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
         VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    auto base = frame * shore::streamStride;
    beginDrawing(cmd, &hdr, nullptr, false);
    contact.bind(cmd, frame, &params[frame]);
    vkCmdDrawIndirect(cmd, stream.handle, base + contactOffset, 1, 0);
    vkCmdEndRendering(cmd);
    beginDrawing(cmd, &hdr, &depth, false);
    stone.bind(cmd, frame, &params[frame]);
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexedIndirect(cmd, stream.handle, base, 1, 0);
    vkCmdEndRendering(cmd);
}
} // namespace fly
