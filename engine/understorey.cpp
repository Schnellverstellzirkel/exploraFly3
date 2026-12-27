#include "understorey.hpp"
#include "buffer_dependency.hpp"
#include "scene.hpp"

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

void Understorey::project(Uniforms &data, Point eye) const {
    // Keep an 8 m half extent at a fixed world phase in both axes.
    // Quantize before converting the phase to the scene's float frame.
    V3 axis = unit(data.sky.sun.xyz());
    V3 x = unit(cross(zenith, axis), east);
    auto row = [&](V3 v) {
        double centre = dot(eye - Point{}, v) * (lightSide / 16.);
        return pack(v * .125, (centre - std::round(centre)) * (2. / lightSide));
    };
    data.bedX = row(x);
    data.bedY = row(cross(axis, x));
}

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
        c.all = c.draw;
        c.footprint = {6 * 5, 0, k * 6 * 5, 0};
        c.start = base;
        c.firstVertex = shape.firstVertex;
        c.step = shape.vertexCount;
        c.radius = shape.radius;
        base += sites * (k == undergrowth::dwarf ? 2 : 1);
        c.end = base;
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
    direct.create(gpu, {lightSide, lightSide}, VK_FORMAT_D16_UNORM,
                  VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    sun.graphics(gpu, "plant_sun.vert", nullptr,
                 {VK_FORMAT_UNDEFINED, VK_FORMAT_D16_UNORM, VK_CULL_MODE_NONE},
                 {scene, instances, library});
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
    auto half = side / 2;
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
    beginDrawing(cmd, nullptr, &direct, true);
    emit(cmd, frame, sun, offsetof(Record, all));
    vkCmdEndRendering(cmd);
    direct.transition(cmd, sampled);
}

void Understorey::draw(VkCommandBuffer cmd, uint32_t frame, Image &hdr, Image &depth,
                       bool clear) const {
    beginDrawing(cmd, &hdr, &depth, false, {}, clear);
    emit(cmd, frame, plants, offsetof(Record, draw));
    vkCmdEndRendering(cmd);
}

void Understorey::emit(VkCommandBuffer cmd, uint32_t frame, const Pass &pass,
                       VkDeviceSize offset) const {
    pass.bind(cmd, frame);
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT16);
    for (unsigned k = 0; k < commands.size(); ++k) {
        vkCmdDrawIndexedIndirect(cmd, stream.handle, frame * stride + k * sizeof(Record) + offset,
                                 1, 0);
    }
}
} // namespace fly
