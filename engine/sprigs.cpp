#include "sprigs.hpp"
#include "buffer_dependency.hpp"
#include "forest.hpp"
#include "spray.hpp"
#include <stdexcept>

namespace fly {
namespace {
uint32_t pair(double u, double v) {
    auto h = [](double t) {
        return unsigned(int(std::round(32767. * std::clamp(t, -1., 1.)))) & 65535u;
    };
    return h(u) | (h(v) << 16);
}

uint32_t byte(double t) {
    return uint32_t(int(std::round(127. * std::clamp(t, -1., 1.)))) & 255u;
}

// Pack the direction away from the needle's stem in two spare bytes.
uint32_t radialCode(V3 d) {
    d = d / (std::abs(d.x) + std::abs(d.y) + std::abs(d.z));
    if (d.z < 0.) {
        d = {std::copysign(1. - std::abs(d.y), d.x), std::copysign(1. - std::abs(d.x), d.y)};
    }
    return byte(d.x) | byte(d.y) << 8;
}

using Tip = std::array<uint32_t, 4>;
constexpr auto produce = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
constexpr auto consume =
    VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
constexpr auto write = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
constexpr auto read = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
constexpr auto transfer = VK_ACCESS_2_TRANSFER_WRITE_BIT;
} // namespace

void Sprigs::create(const Gpu &gpu, const branches::Library &plants, Binding scene, Binding stems,
                    Binding groups, Binding coarse) {
    using namespace branches;
    using detail::Spray;
    multi = gpu.multiIndirect;
    std::vector<uint32_t> table((plants.vertices.size() + 1) / 2 + plants.sockets.size());
    size_t tail = (plants.vertices.size() + 1) / 2;
    for (int s = 0; s < speciesCount; ++s) {
        for (int j = 0; j < variants; ++j) {
            auto span = plants.clusters[s][j];
            if (span.count > perTree || tail + span.start >= 1u << 20) {
                throw std::runtime_error("Terminal links out of range");
            }
            for (unsigned i = 0; i < span.count; ++i) {
                auto socket = plants.sockets[span.start + i];
                for (uint32_t v = socket.vertex; v < socket.vertex + socket.count; v++) {
                    table[v / 2] |= (i + 1) << ((v & 1u) * 16);
                }
                table[tail + span.start + i] = socket.vertex | (uint32_t(socket.count) << 24);
            }
            span.start += uint32_t(tail);
            spans[s * variants + j] = span;
        }
    }
    links.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, table.data(), 4 * table.size());
    std::vector<Tip> vertices;
    std::vector<uint16_t> indices;
    detail::TuftMap maps;
    // Two variants per species followed by two levels of conifer reductions.
    std::array<Spray, types> forms;
    for (unsigned id = 0; id < types; ++id) {
        auto &spray = forms[id];
        if (id < 6) {
            spray.grow(Species(id / 2), int(id % 2));
        }
        if (id < 4) {
            maps.reduce(spray, Species(id / 2), forms[6 + id], forms[10 + id]);
        }
        auto &command = init.commands[id];
        command.firstIndex = uint32_t(indices.size());
        command.indexCount = uint32_t(spray.indices.size());
        command.vertexOffset = int32_t(vertices.size());
        indices.insert(indices.end(), spray.indices.begin(), spray.indices.end());
        for (const auto &q : spray.vertices) {
            auto p = q.p, n = q.normal;
            bool strand = norm2(q.radial) > 0.;
            auto extra = strand ? radialCode(q.radial) : byte(q.warm);
            auto z = pair(2. * p.z / Spray::width, q.side);
            if (strand) {
                // The second half of this word stores the signed radius
                // and the depth displacement from the tuft section.
                double field = id < 2 ? 24. : 96.;
                z = (z & 65535u) | (byte(q.side) << 16) | (byte(q.lift / field) << 24);
            }
            auto parameter = id >= 6 && q.light > 0.
                                 ? pair(q.along, 0.) | (byte(q.lift / 60.) << 16)
                                 : byte(q.along) | (extra << 8);
            vertices.push_back(
                {pair(1.6 * p.x / Spray::width, .97 * p.y / Spray::lengthMM), z,
                 byte(n.x) | (byte(n.y) << 8) | (byte(n.z) << 16) | (byte(.59 * q.light) << 24),
                 parameter | (id << 24)});
        }
    }
    if (indices.size() & 1) {
        indices.push_back(0);
    }
    firstIndex = vertices.size() * sizeof(Tip);
    geometry.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    vertices.data(), firstIndex, indices.data(), indices.size() * 2);
    auto tips = storage(geometry);
    tips.buffer.range = firstIndex;
    sections.upload(gpu, {maps.width, maps.height}, VK_FORMAT_R8G8B8A8_UNORM, maps.pixels.data(),
                    maps.pixels.size(), maps.mips);
    constexpr auto bytes = sizeof(Record) + trees * perTree * 8 + types * limit * 80;
    stream.create(gpu, bytes,
                  VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                      VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                  false);
    auto data = {
        scene, stems, groups, slot(8, coarse), slot(12, storage(links)), slot(13, storage(stream))};
    constexpr unsigned size = sizeof(Forest::Packet);
    choose.compute(gpu, "sprigs.comp", data, size);
    publish.compute(gpu, "sprigs_emit.comp", data, size);
    visible.graphics(gpu, "sprigs.vert", "sprigs.frag",
                     {VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_D32_SFLOAT, VK_CULL_MODE_NONE},
                     {scene, slot(8, tips), slot(9, texture(sections, gpu.linear)),
                      slot(13, storage(stream))},
                     size);
}

void Sprigs::prepare(VkCommandBuffer cmd, uint32_t frame, const void *packet, unsigned count,
                     unsigned length) {
    bufferDependency(cmd, stream, 0, stream.size, consume | produce | updateStages,
                     write | transfer, updateStages | produce, transfer | read | write);
    vkCmdUpdateBuffer(cmd, stream.handle, 0, sizeof(init), &init);
    bufferDependency(cmd, stream, 0, sizeof(init), updateStages, transfer, produce, read | write);
    choose.bind(cmd, frame, packet);
    vkCmdDispatch(cmd, (length + 63) / 64, count, 1);
    bufferDependency(cmd, stream, 0, stream.size, produce | updateStages, write | transfer,
                     produce | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT,
                     read | write | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT);
    publish.bind(cmd, frame, packet);
    vkCmdDispatchIndirect(cmd, stream.handle, offsetof(Record, emit));
    bufferDependency(cmd, stream, 0, stream.size, produce | updateStages, write | transfer, consume,
                     VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | read);
}

void Sprigs::draw(VkCommandBuffer cmd, uint32_t frame, const void *packet) const {
    visible.bind(cmd, frame, packet);
    vkCmdBindIndexBuffer(cmd, geometry.handle, firstIndex, VK_INDEX_TYPE_UINT16);
    constexpr auto step = sizeof(VkDrawIndexedIndirectCommand);
    if (multi) {
        vkCmdDrawIndexedIndirect(cmd, stream.handle, 0, types, step);
    } else {
        for (uint32_t i = 0; i < types; i++) {
            if (init.commands[i].indexCount) {
                vkCmdDrawIndexedIndirect(cmd, stream.handle, step * i, 1, step);
            }
        }
    }
}
} // namespace fly
