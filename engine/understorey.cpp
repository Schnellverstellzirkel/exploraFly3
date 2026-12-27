#include "understorey.hpp"
#include "buffer_dependency.hpp"

#include <algorithm>
#include <cassert>

namespace fly {
namespace {
constexpr auto consume =
    VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
constexpr auto produce = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
constexpr auto write = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
constexpr auto read = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
constexpr auto transfer = VK_ACCESS_2_TRANSFER_WRITE_BIT;
} // namespace

void Understorey::create(const Gpu &gpu, Binding scene, const Image &ground, const Image &lakeMask,
                         const Image &climate, const Image &grove, const Image &grass,
                         Binding influence, const Buffer &lanes, const Buffer &villages) {
    auto plants3d = undergrowth::grow();
    uint32_t base = 0;
    for (unsigned k = 0; k < commands.size(); ++k) {
        auto &c = commands[k];
        auto &shape = plants3d.forms[k];
        // Encode the family in the unused high bits of the local vertex
        // index. This keeps firstInstance zero on every Vulkan device.
        c.draw = {shape.indexCount, 0, shape.firstIndex, int32_t(k << 16), 0};
        c.footprint = {6 * 5, 0, k * 6 * 5, 0};
        c.start = base;
        c.firstVertex = shape.firstVertex;
        c.step = shape.vertexCount;
        c.radius = shape.radius;
        base += sites * (k == undergrowth::dwarf ? 2 : 1);
    }
    assert(base == 4 * sites);
    indexOffset = sizeof(undergrowth::Vertex) * plants3d.vertices.size();
    geometry.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    plants3d.vertices.data(), indexOffset, plants3d.indices.data(),
                    plants3d.indices.size() * sizeof(uint16_t));
    stream.create(gpu, stride * framesInFlight,
                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                      VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                  false);
    auto instances = storage(stream, stride);
    place.compute(gpu, "understorey.comp",
                  {scene, instances, texture(ground, gpu.repeat), texture(lakeMask, gpu.linear),
                   texture(climate, gpu.linear), slot(25, texture(grass, gpu.repeat)),
                   slot(26, storage(lanes)), slot(28, storage(villages)),
                   slot(31, texture(grove, gpu.nearest)), influence},
                  sizeof(float) * 4);
    auto library = storage(geometry);
    library.buffer.range = indexOffset;
    shade.create(gpu, {768, 768}, VK_FORMAT_R8_UNORM,
                 VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    integrate.graphics(gpu, "leaf_area.vert", "leaf_area.frag",
                       {.color = shade.format,
                        .depth = VK_FORMAT_UNDEFINED,
                        .cull = VK_CULL_MODE_NONE,
                        .writeDepth = false,
                        .additive = true},
                       {scene, instances, library});
    plants.graphics(gpu, "understorey.vert", "understorey.frag",
                    {.color = VK_FORMAT_R16G16B16A16_SFLOAT, .cull = VK_CULL_MODE_NONE},
                    {scene, instances, library});
}

void Understorey::prepare(VkCommandBuffer cmd, uint32_t frame, float focal) {
    float reach = std::clamp(focal * .025f, 11.f, 26.f);
    auto half = uint32_t(reach * .4f) + 1;
    assert(half * 2 <= side);
    float settings[]{reach, float(half), focal, float(undergrowth::variants)};
    bufferDependency(cmd, stream, frame * stride, stride, consume | produce | updateStages,
                     write | transfer, updateStages | produce, transfer | write);
    vkCmdUpdateBuffer(cmd, stream.handle, frame * stride, sizeof(commands), commands.data());
    bufferDependency(cmd, stream, frame * stride, sizeof(commands), updateStages, transfer, produce,
                     read | write);
    place.bind(cmd, frame, settings);
    vkCmdDispatch(cmd, 2 * half, 2 * half, 1);
    bufferDependency(cmd, stream, frame * stride, stride, produce | updateStages, write | transfer,
                     consume, VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | read);
    beginDrawing(cmd, &shade, nullptr, false, {}, true);
    integrate.bind(cmd, frame);
    for (unsigned k = 0; k < commands.size(); ++k) {
        vkCmdDrawIndirect(cmd, stream.handle,
                          frame * stride + k * sizeof(Record) + offsetof(Record, footprint), 1, 0);
    }
    vkCmdEndRendering(cmd);
    shade.transition(cmd, sampled);
}

void Understorey::draw(VkCommandBuffer cmd, uint32_t frame, Image &hdr, Image &depth,
                       bool clear) const {
    beginDrawing(cmd, &hdr, &depth, false, {}, clear);
    plants.bind(cmd, frame);
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT16);
    for (unsigned k = 0; k < commands.size(); ++k) {
        vkCmdDrawIndexedIndirect(cmd, stream.handle, frame * stride + k * sizeof(Record), 1, 0);
    }
    vkCmdEndRendering(cmd);
}
} // namespace fly
