#include "outcrops.hpp"
#include "buffer_dependency.hpp"
#include "joint.hpp"
#include "patches.hpp"
#include <cstddef>
#include <cstdlib>
#include <vector>

namespace fly {
namespace {
constexpr auto consume =
    VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
constexpr auto produce = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
constexpr auto write = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
constexpr auto read = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
constexpr auto transfer = VK_ACCESS_2_TRANSFER_WRITE_BIT;
constexpr auto indirect = VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT;

// Every bilinear tap lies between chart samples. The two successive
// shears may use different extrema, so bound the full parallelogram.
float maximumSlip(const joint::Charts &charts, V3 gain) {
    int u = 0, v = 0;
    for (auto p : charts.values) {
        v = std::max(v, std::abs(int(p.east)));
        u = std::max(u, std::abs(int(p.north)));
    }
    V3 a = joint::dualU * u, b = joint::dualV * v;
    double scale = std::abs(gain.x) + std::abs(gain.y) + std::abs(gain.z);
    return float((4. / 32767.) * scale * std::max(length(a + b), length(a - b)));
}
} // namespace

void Outcrops::setup(const Gpu &gpu, const Terrain &field, const Survey *cover,
                     const ContactLakes *lakes) {
    const char *request = std::getenv("EF3_OUTCROP");
    if (!gpu.multiIndirect || gpu.properties.limits.maxDrawIndirectCount < bins) {
        return;
    }
    pitch = request ? float(std::atof(request)) : 8.f;
    if (!(pitch >= 2.f && pitch <= 64.f)) {
        return;
    }
    auto map = std::make_shared<joint::Exposure>();
    if (!map->build(field, cover, lakes)) {
        return;
    }
    exposure = std::move(map);
}

void Outcrops::create(const Gpu &gpu, Binding heights, Binding patches, Binding lake,
                      Binding grades) {
    if (!exposure) {
        return;
    }
    static const joint::Charts f;
    exposure->charts = &f;
    struct Pages {
        std::array<uint32_t, 16> addresses;
        float fullSlip;
    };
    static_assert(offsetof(Pages, fullSlip) == 64);
    Pages data{directory, maximumSlip(f, exposure->gain)};
    pages.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &data, sizeof data);
    auto slopes = f.atlas();
    charts.upload(gpu, {joint::side, 2 * (joint::side + 2)}, VK_FORMAT_R16G16B16A16_SNORM,
                  slopes.data(), slopes.size() * sizeof(slopes[0]));
    std::vector<uint16_t> table;
    for (int k = 0; k < bins; ++k) {
        int n = 1 << k, step = 32 / n;
        auto &packet = commands[k];
        packet.firstIndex = uint32_t(table.size());
        packet.vertexOffset = k << 16;
        for (int j = 0; j < n; ++j) {
            for (int i = 0; i + j < n; ++i) {
                int a = step * (i + (j << 8)), b = a + step, c = a + (step << 8);
                for (auto p : {a, b, c}) {
                    table.push_back(uint16_t(p));
                }
                if (i + j + 1 < n) {
                    for (auto p : {b, c + step, c}) {
                        table.push_back(uint16_t(p));
                    }
                }
            }
        }
        packet.indexCount = uint32_t(table.size()) - packet.firstIndex;
    }
    indices.upload(gpu, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, table.data(),
                   table.size() * sizeof(uint16_t));
    static_assert(sizeof(commands) == 140);
    // Keep the 7 indirect packets and the link count at their original offsets.
    static_assert(header == sizeof(commands) + 5 * sizeof(uint32_t));
    stream.create(gpu, header + payloadBytes,
                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  false);
    cut.compute(gpu, "strips.comp",
                {heights, patches, lake, grades, storage(stream), storage(pages)}, 128);
    finish.compute(gpu, "strips_end.comp", {storage(stream)});
    dice.graphics(gpu, "strips.vert", nullptr, {}, {storage(stream), texture(charts, gpu.repeat)},
                  128);
}

void Outcrops::prepare(VkCommandBuffer cmd, uint32_t frame, const void *params, uint32_t count,
                       uint32_t offset, uint32_t indexCount) {
    bufferDependency(cmd, stream, 0, stream.size, consume | produce | updateStages,
                     write | transfer, updateStages | produce, transfer | read | write);
    commands.back() = {indexCount, count, 0, 0, offset};
    vkCmdUpdateBuffer(cmd, stream.handle, 0, sizeof(commands), commands.data());
    vkCmdFillBuffer(cmd, stream.handle, sizeof(commands), 2 * sizeof(uint32_t), 0);
    bufferDependency(cmd, stream, 0, header, updateStages, transfer, produce, write | read);
    cut.bind(cmd, frame, params);
    vkCmdDispatch(cmd, count, 1, 1);
    bufferDependency(cmd, stream, 0, header, produce, write, produce, read | write);
    finish.bind(cmd, frame);
    vkCmdDispatch(cmd, 1, 1, 1);
    bufferDependency(cmd, stream, 0, stream.size, produce | updateStages, write | transfer, consume,
                     indirect | read);
}

void Outcrops::draw(VkCommandBuffer cmd, uint32_t frame, const void *params,
                    const Pass *alternate) const {
    // One ordinary terrain draw covers the full set in case of overflow.
    vkCmdDrawIndexedIndirect(cmd, stream.handle, bins * sizeof(Command), 1, 0);
    (alternate ? *alternate : dice).bind(cmd, frame, params);
    vkCmdBindIndexBuffer(cmd, indices.handle, 0, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexedIndirect(cmd, stream.handle, 0, bins, sizeof(Command));
}
} // namespace fly
