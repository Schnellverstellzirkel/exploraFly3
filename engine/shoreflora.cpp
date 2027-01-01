#include "buffer_dependency.hpp"
#include "shoreflora.hpp"
#include "shoreflora_mesh.hpp"
#include "shoreflora_bush.hpp"
#include "contact.lakes.hpp"
#include "lanes.hpp"
#include "outcrops.hpp"
#include "survey.hpp"

namespace fly {
namespace {
struct Placement {
    shore::Parameters view;
    F4 detail;
};
static_assert(sizeof(Placement) == 48);

constexpr VkDeviceSize groupStride = sizeof(shore::Group) * shore::jobLimit;
constexpr VkDeviceSize bankStride = sizeof(shore::Block) * shore::chartLimit;
static_assert(groupStride % 256 == 0 && bankStride % 256 == 0);
constexpr VkDeviceSize contactOffset = sizeof(VkDrawIndexedIndirectCommand);
constexpr VkDeviceSize indexOffset = offsetof(shore::Library, indices);
constexpr VkDeviceSize twigIndexOffset = offsetof(shore::Shrubs, indices);
constexpr VkDeviceSize shootOffset = 64;
static_assert(offsetof(shore::Shrubs, terminals) ==
              twigIndexOffset + shore::bushIndices * sizeof(uint16_t));
constexpr VkDeviceSize shrubOffset = contactOffset + sizeof(VkDrawIndirectCommand);
constexpr auto shaderAccess =
    VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;

void clearMask(VkCommandBuffer cmd, Image &target) {
    Use rw = colorWrite;
    rw.access |= VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
    target.transition(cmd, rw);
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = target.view;
    color.imageLayout = rw.layout;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea.extent = target.extent;
    info.layerCount = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &color;
    vkCmdBeginRendering(cmd, &info);
    VkViewport vp{0, 0, float(target.extent.width), float(target.extent.height), 0, 1};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &info.renderArea);
}
} // namespace

void ShoreFlora::settle(const Terrain &field, ContactLakes &lakes, const Survey &land) {
    chart.reset();
    lakes.shoreline.reset();
    if (land.cells[0].empty() && land.cells[1].empty()) {
        return;
    }
    // Include the uncut approaches to bridges in the setback. Standalone
    // terrain has no road network.
    std::vector<uint32_t> roads;
    if (field.surveyPath.empty()) {
        roads = lanes::read("assets/lanes.efl");
    }
    auto coast = std::make_shared<shore::Chart>();
    coast->build(field, lakes, land, roads);
    chart = lakes.shoreline = std::move(coast);
}

void ShoreFlora::create(const Gpu &gpu, Binding scene, const Image &heights, const Image &lakeMask,
                        const Image &vegetation, const Image &rock, const Image &climate,
                        const Image &shadow, const Image &clouds, const Image &scatter,
                        const Image &through, const Image &depth, const Buffer &lanes,
                        const Buffer &grades, const Image &grass, const Image *branchAtlas,
                        const Image *plots, const Buffer *villageCover, const Image *cloudView,
                        const Image *crests, const Image *strata, const Outcrops *outcrops) {
    heath = strata && strata->view;
    const bool cliffs = outcrops && outcrops->exposure && outcrops->charts.view;
    slip = cliffs ? outcrops->exposure->gain : V3{};
    auto library = shore::fractures();
    geometry.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    &library, indexOffset, library.indices.data(), sizeof library.indices);
    banks.create(gpu, bankStride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    groups.create(gpu, groupStride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    stream.create(gpu, shore::streamStride * framesInFlight,
                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                      VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                  false);
    auto instances = storage(stream, shore::streamStride);
    instances.buffer.range = shore::streamLength;
    hasPlots = plots && plots->view;
    hasBuildings = villageCover && villageCover->handle;
    // R8 has zero blue, the cloud-layer opacity channel.
    auto layer = slot(8, texture(cloudView && cloudView->view ? *cloudView : lakeMask, gpu.linear));
    auto sky = texture(clouds, gpu.repeat);
    place.compute(
        gpu, "shoreflora.comp",
        {scene, instances, storage(groups, groupStride), texture(heights, gpu.linear),
         texture(lakeMask, gpu.linear), texture(climate, gpu.linear), texture(shadow, gpu.repeat),
         sky, slot(9, storage(banks, bankStride)),
         slot(16, texture(strata ? *strata : rock, gpu.repeat)),
         slot(17, texture(vegetation, gpu.linear)), slot(25, texture(grass, gpu.repeat)),
         slot(26, storage(lanes)), slot(27, texture(hasPlots ? *plots : vegetation, gpu.linear)),
         slot(28, storage(hasBuildings ? *villageCover : lanes)), slot(29, storage(grades)),
         slot(37, texture(cliffs ? outcrops->charts : heights, gpu.repeat))},
        sizeof(Placement));
    Raster shade{};
    shade.color = VK_FORMAT_R16G16B16A16_SFLOAT;
    stone.graphics(gpu, "shoreflora.vert", "shoreflora.frag", shade,
                   {scene, instances, storage(geometry), texture(scatter, gpu.linear),
                    texture(through, gpu.linear), sky, slot(7, texture(rock, gpu.repeat)), layer,
                    slot(9, texture(crests ? *crests : lakeMask, gpu.nearest)),
                    slot(10, texture(strata ? *strata : rock, gpu.repeat))},
                   sizeof(shore::Parameters));
    shade.cull = VK_CULL_MODE_NONE;
    if (branchAtlas && branchAtlas->view) {
        auto stems = shore::coppice();
        twigs.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                     &stems, sizeof stems);
        shrub.graphics(gpu, "shoreflora_bush.vert", "shoreflora_bush.frag", shade,
                       {scene, instances, storage(twigs), texture(scatter, gpu.linear),
                        texture(through, gpu.linear), sky, texture(*branchAtlas, gpu.linear),
                        layer},
                       sizeof(shore::Parameters));
        if (heath) {
            shoots.graphics(gpu, "shoreflora_leaf.vert", "shoreflora_leaf.frag", shade,
                            {scene, instances, storage(twigs), texture(scatter, gpu.linear),
                             texture(through, gpu.linear), sky, texture(*branchAtlas, gpu.linear),
                             layer},
                            sizeof(shore::Parameters));
        }
    }
    shade.depth = VK_FORMAT_UNDEFINED;
    shade.writeDepth = false;
    shade.blend = true;
    if (shrub.pipeline) {
        Raster silhouette = shade;
        silhouette.color = VK_FORMAT_R8_UNORM;
        canopy.create(gpu,
                      {shore::maskColumns * shore::maskSide, shore::maskRows * shore::maskSide},
                      silhouette.color,
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                          VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        mask.graphics(gpu, "shoreflora_mask.vert", "shoreflora_mask.frag", silhouette,
                      {scene, instances, storage(twigs), texture(*branchAtlas, gpu.linear)},
                      sizeof(shore::Parameters));
    }
    contact.graphics(gpu, "shoreflora_contact.vert", "shoreflora_contact.frag", shade,
                     {scene, instances, storage(geometry), texture(depth, gpu.nearest),
                      texture(shrub.pipeline ? canopy : rock, gpu.linear),
                      storage(shrub.pipeline ? twigs : geometry), layer,
                      slot(9, texture(crests ? *crests : lakeMask, gpu.nearest))},
                     sizeof(shore::Parameters));
}

uint32_t ShoreFlora::prepare(VkCommandBuffer cmd, uint32_t frame, const Terrain &field,
                             const Tiles &tiles, const Camera &camera, VkExtent2D size,
                             double density) {
    auto jobs = static_cast<shore::Group *>(groups.ptr) + frame * shore::jobLimit;
    auto &count = counts[frame];
    count = shore::select(field, tiles, camera, size, density, params[frame],
                          std::span<shore::Group, shore::maxGroups>(jobs, shore::maxGroups),
                          &nearby[frame], shoots.pipeline != VK_NULL_HANDLE);
    if (chart && params[frame].limits.x > 0) {
        auto &p = params[frame];
        auto records = static_cast<shore::Block *>(banks.ptr) + frame * shore::chartLimit;
        unsigned n = chart->gather(field.origin, camera, double(size.width) / size.height,
                                   p.limits.x, records);
        for (unsigned i = 0; i < n; i += 64) {
            jobs[count++] = {i, 0x80000000u | std::min(n - i, 64u)};
        }
    }
    if (!count) {
        return 0;
    }
    // Indexed draws share an unindexed contact pass. All begin at
    // instance zero, independent of optional indirect features.
    const uint32_t commands[] = {shore::shapeIndices,
                                 0,
                                 0,
                                 0,
                                 0,
                                 6,
                                 0,
                                 0,
                                 0,
                                 shrub.pipeline ? shore::bushIndices : 0u,
                                 0,
                                 0,
                                 0,
                                 0,
                                 uint32_t(hasPlots),
                                 uint32_t(hasBuildings),
                                 shoots.pipeline ? shore::shootIndices : 0u,
                                 0,
                                 shore::bushIndices,
                                 0,
                                 0};
    static_assert(sizeof commands == shootOffset + sizeof(VkDrawIndexedIndirectCommand));
    static_assert(shrubOffset + sizeof(VkDrawIndexedIndirectCommand) == 56);
    const auto base = frame * shore::streamStride;
    bufferDependency(cmd, stream, base, shore::streamLength,
                     VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                         VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | updateStages,
                     VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT,
                     updateStages | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_TRANSFER_WRITE_BIT | shaderAccess);
    vkCmdUpdateBuffer(cmd, stream.handle, base, sizeof commands, commands);
    bufferDependency(cmd, stream, base, sizeof commands, updateStages,
                     VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     shaderAccess);
    const Placement placement{params[frame], pack(slip, heath ? float(.4 / density) : 0.f)};
    place.bind(cmd, frame, &placement);
    vkCmdDispatch(cmd, count, 1, 1);
    return count;
}

void ShoreFlora::draw(VkCommandBuffer cmd, uint32_t frame, Image &hdr, Image &depth) {
    if (!counts[frame]) {
        return;
    }
    bufferDependency(cmd, stream, frame * shore::streamStride, shore::streamLength,
                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | updateStages,
                     VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
                     VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    auto base = frame * shore::streamStride;
    bool plants = shrub.pipeline && nearby[frame];
    if (plants) {
        clearMask(cmd, canopy);
        mask.bind(cmd, frame, &params[frame]);
        vkCmdBindIndexBuffer(cmd, twigs.handle, twigIndexOffset, VK_INDEX_TYPE_UINT16);
        vkCmdDrawIndexedIndirect(cmd, stream.handle, base + shrubOffset, 1, 0);
        vkCmdEndRendering(cmd);
    }
    beginDrawing(cmd, &hdr, &depth, false);
    stone.bind(cmd, frame, &params[frame]);
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexedIndirect(cmd, stream.handle, base, 1, 0);
    vkCmdEndRendering(cmd);
    depth.transition(cmd, sampled);
    if (mask.pipeline && (plants || !canopy.use.stage)) {
        canopy.transition(cmd, sampled);
    }
    beginDrawing(cmd, &hdr, nullptr, false);
    contact.bind(cmd, frame, &params[frame]);
    vkCmdDrawIndirect(cmd, stream.handle, base + contactOffset, 1, 0);
    vkCmdEndRendering(cmd);
    if (plants) {
        beginDrawing(cmd, &hdr, &depth, false);
        shrub.bind(cmd, frame, &params[frame]);
        vkCmdBindIndexBuffer(cmd, twigs.handle, twigIndexOffset, VK_INDEX_TYPE_UINT16);
        vkCmdDrawIndexedIndirect(cmd, stream.handle, base + shrubOffset, 1, 0);
        if (shoots.pipeline) {
            shoots.bind(cmd, frame, &params[frame]);
            vkCmdDrawIndexedIndirect(cmd, stream.handle, base + shootOffset, 1, 0);
        }
        vkCmdEndRendering(cmd);
    }
}
} // namespace fly
