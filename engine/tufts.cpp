#include "buffer_dependency.hpp"
#include "tufts.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace fly {
namespace {
constexpr uint32_t leavesPerTiller = 4;
constexpr uint32_t indexCount = 15 * leavesPerTiller + 3;
// Synchronization validation models vkCmdUpdateBuffer in different stages
// across loader versions. Both are transfer writes on the same queue.
constexpr VkPipelineStageFlags2 updateStage =
    VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_CLEAR_BIT;

void barrier(VkCommandBuffer cmd, VkPipelineStageFlags2 from, VkAccessFlags2 writes,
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

tufts::Work tufts::select(const Terrain &field, const Camera &camera, VkExtent2D size) {
    if (!size.width || !size.height || field.width < gridSide || field.height < gridSide) {
        return {};
    }
    if (!(camera.verticalFov > 1.e-5 && camera.verticalFov < std::numbers::pi)) {
        return {};
    }
    auto p = camera.eye - field.origin;
    if (!(p.z > -61. && p.z < 4030. && p.x > -61. && p.y > -61. &&
          p.x < field.width * gridStep + 61. && p.y < field.height * gridStep + 61.)) {
        return {};
    }
    // All survey islands have a deep-water seam wider than the active disc.
    int col = std::max(0, int(p.x / regionWidth)), row = std::max(0, int(p.y / regionWidth));
    Region island = field.regions.at(col, row);
    if (island > Region::skye) {
        return {};
    }
    double focal = .5 * size.height / std::tan(.5 * camera.verticalFov);
    double radius = std::clamp(focal * .065, 18., 60.);
    int loX = std::max(0, int((p.x - radius) / gridStep) - 1);
    int loY = std::max(0, int((p.y - radius) / gridStep) - 1);
    int hiX = std::min(field.width - 1, int((p.x + radius) / gridStep) + 2);
    int hiY = std::min(field.height - 1, int((p.y + radius) / gridStep) + 2);
    // The sub-grid evaluator stays in the source height interval. Reject
    // high flight and open sea before issuing a single GPU command.
    uint16_t top = 0, bottom = 65535;
    for (int y = loY; y <= hiY; ++y) {
        auto h = field.values.data() + size_t(y) * field.width;
        for (int x = loX; x <= hiX; ++x) {
            top = std::max(top, h[x]);
            bottom = std::min(bottom, h[x]);
        }
    }
    if (top <= 2048 || p.z > altitude(top) + radius + 1. || p.z < altitude(bottom) - radius - 1.) {
        return {};
    }
    int half = int(std::floor(radius / 2.5)) + 1;
    double x = .5 * size.width / focal, y = .5 * size.height / focal;
    double solid = 4. * std::atan((x * y) / std::sqrt(1. + x * x + y * y));
    double density = std::min({22000., focal * focal / 48., tufts::capacity / (2. * (solid + 1.))});
    // Conservative bounds of the elevation gates in tufts.comp. Keep the
    // original opaque pipeline anywhere the entire grass disc lies outside.
    bool alpine = island <= Region::olden && p.z + radius > 710. && p.z - radius < 1600.;
    return {{{float(radius), float(density), float(1. / focal), float(half)}}, uint32_t(2 * half),
            alpine};
}

void Tufts::create(const Gpu &gpu, Binding scene, const Terrain &field, const Image &ground,
                   const Image &lakeMask, const Image &vegetation, const Image &regionalCover,
                   const Image &grass, const Image &strata, const Buffer &grades,
                   const Image &climate, const Image &shadow,
                   const Image &clouds, const Image &plots, const Buffer &lanes,
                   const Image &aircraftMap, const Image &scatter, const Image &through,
                   const Buffer &villages, Binding grove, Binding bed, Binding shadowDetail,
                   Binding branchShadow) {
    bool used = false, benches = false;
    for (int y = 0; y < field.height / gridSide; ++y) {
        for (int x = 0; x < field.width / gridSide; ++x) {
            auto region = field.regions.at(x, y);
            used |= region <= Region::skye;
            benches |= region <= Region::olden;
        }
    }
    if (!used) {
        return;
    }
    // One seven-vertex tapered strip for each leaf. Adjacent triangles share
    // every shoulder, maintaining both the curvature and post-transform reuse.
    std::array<uint16_t, indexCount> order{};
    unsigned head = 0;
    for (unsigned leaf = 0; leaf < leavesPerTiller; ++leaf) {
        for (auto index : {0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5, 4, 5, 6}) {
            order[head++] = uint16_t(7 * leaf + index);
        }
    }
    for (auto i : {28, 29, 30}) {
        order[head++] = i;
    }
    indices.upload(gpu, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, order.data(), sizeof(order));
    stream.create(gpu, tufts::stride * framesInFlight,
                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                      VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                  false);
    Binding records = storage(stream, tufts::stride);
    place.compute(
        gpu, "tufts.comp",
        {scene, records, texture(ground, gpu.repeat), texture(lakeMask, gpu.linear),
         texture(climate, gpu.linear), texture(shadow, gpu.repeat), texture(clouds, gpu.repeat),
         texture(scatter, gpu.linear), texture(through, gpu.linear),
         slot(14, texture(aircraftMap, gpu.nearest)), slot(16, texture(strata, gpu.repeat)),
         slot(17, texture(vegetation, gpu.linear)), slot(23, texture(regionalCover, gpu.linear)),
         slot(25, texture(grass, gpu.repeat)),
         slot(26, storage(lanes)), slot(27, texture(plots, gpu.linear)),
         slot(28, storage(villages)), slot(30, storage(grades)), grove, bed, shadowDetail,
         branchShadow},
        sizeof(tufts::Limits));
    Raster raster{};
    raster.color = VK_FORMAT_R16G16B16A16_SFLOAT;
    raster.cull = VK_CULL_MODE_NONE;
    leaves.graphics(gpu, "tufts.vert", "tufts.frag", raster, {scene, records},
                    sizeof(tufts::Limits));
    if (benches) {
        raster.dualSource = gpu.dualSource;
        raster.blend = !gpu.dualSource;
        alpine.graphics(gpu, "tufts_alpine.vert",
                        gpu.dualSource ? "tufts_coverage.frag" : "tufts_alpine.frag", raster,
                        {scene, records}, sizeof(tufts::Limits));
    }
}

bool Tufts::prepare(VkCommandBuffer cmd, uint32_t frame, const Terrain &field, const Camera &camera,
                    VkExtent2D size) {
    if (!stream.handle) {
        return false;
    }
    auto &active = work[frame];
    active = tufts::select(field, camera, size);
    if (!active.side) {
        return false;
    }
    VkDrawIndexedIndirectCommand command{indexCount, 0, 0, 0, 0};
    bufferDependency(cmd, stream, frame * tufts::stride, tufts::stride,
                     VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                         VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | updateStages,
                     VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT,
                     updateStages | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    vkCmdUpdateBuffer(cmd, stream.handle, frame * tufts::stride, sizeof(command), &command);
    barrier(cmd, updateStage, VK_ACCESS_2_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
            VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    place.bind(cmd, frame, &active.params);
    vkCmdDispatch(cmd, active.side, active.side, 1);
    return true;
}

void Tufts::draw(VkCommandBuffer cmd, uint32_t frame, Image &hdr, Image &depth) const {
    auto &active = work[frame];
    if (!active.side) {
        return;
    }
    barrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | updateStage,
            VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
            VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    beginDrawing(cmd, &hdr, &depth, false);
    (active.alpine ? alpine : leaves).bind(cmd, frame, &active.params);
    vkCmdBindIndexBuffer(cmd, indices.handle, 0, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexedIndirect(cmd, stream.handle, frame * tufts::stride, 1, 0);
    vkCmdEndRendering(cmd);
}
} // namespace fly
