#include "stand.hpp"
#include "buffer_dependency.hpp"
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace fly {
namespace {
struct Header {
    char magic[8];
    uint32_t size;
    int32_t x, y;
    uint32_t side;
};

struct Tree {
    uint32_t xy, shape;
    float base;
    uint32_t seed;
};

static_assert(sizeof(Tree) == 16 && sizeof(Header) == 24);

uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

constexpr auto compute = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
constexpr auto writes = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
constexpr auto reads = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
constexpr auto drawStages =
    VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
} // namespace

void Stand::create(const Gpu &gpu, Binding scene, Binding shadow, Raster raster, VkExtent2D size,
                   const HeightMesh &ground, std::span<const uint8_t> data) {
    Header header{};
    if (data.size() >= sizeof(header)) {
        std::memcpy(&header, data.data(), sizeof(header));
    }
    if (std::memcmp(header.magic, "EFSTAND1", 8) || header.size == 0 || header.size > 1u << 20 ||
        data.size() != sizeof(header) + 8 * header.size || header.side != 4096) {
        throw std::runtime_error("Invalid woodland survey");
    }
    count = header.size;
    std::array<uint32_t, models> population{};
    {
        std::vector<Tree> stand(count);
        for (unsigned i = 0; i < count; ++i) {
            auto &t = stand[i];
            uint16_t code[4];
            std::memcpy(code, data.data() + sizeof(header) + 8 * i, 8);
            float x = header.x + code[0] / 16.f, y = header.y + code[1] / 16.f;
            float h = code[2] / 256.f, r = code[3] / 256.f;
            t.base = float(ground.height(x, y));
            if (!std::isfinite(t.base) || std::abs(x) >= 32768 || std::abs(y) >= 32768 || h < .5f ||
                h > 64.f || r < .2f || r > 32.f) {
                throw std::runtime_error("Invalid measured crown");
            }
            t.xy = code[0] | (uint32_t(code[1]) << 16);
            t.shape = code[2] | (uint32_t(code[3]) << 16);
            uint32_t seed = mix(t.xy);
            // Classify growth habit by crown spread and height, with a
            // small deterministic scatter where the envelopes overlap.
            float jitter = float((seed >> 8) & 255u) / 255.f;
            unsigned type =
                h < 5.4f + 3.1f * jitter ? 0u : (r / h < .25f + .18f * jitter ? 1u : 2u);
            t.seed = (seed & ~3u) | type;
            ++population[type * 4 + ((seed >> 12) & 3u)];
        }
        trees.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, stand.data(),
                     stand.size() * sizeof(Tree));
    }
    multi = gpu.multiIndirect && gpu.properties.limits.maxDrawIndirectCount >= draws;
    auto library = branches::build(branches::Habitat::hillCountry);
    strips.upload(gpu, {library.width, library.width}, VK_FORMAT_R8G8B8A8_UNORM,
                  library.atlas.data(), library.atlas.size(), library.mips);
    indexOffset = library.vertices.size() * sizeof(branches::Vertex);
    uint32_t at = 0;
    for (int model = 0; model < models; ++model) {
        for (int level = 0; level < branches::levels; ++level) {
            auto d = library.draw[model / branches::variants][model % branches::variants][level];
            auto &b = batches[model * branches::levels + level];
            b.first = at;
            b.command = {d.indexCount, 0, d.firstIndex, int32_t(d.firstVertex), multi ? at : 0};
            at += population[model];
        }
    }
    auto &quad = batches.back();
    quad.first = at;
    quad.command = {6, 0, uint32_t(library.indices.size()), 0, multi ? at : 0};
    library.indices.insert(library.indices.end(), {0, 1, 2, 2, 1, 3});
    if (library.indices.size() & 1) {
        library.indices.push_back(0);
    }
    geometry.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    library.vertices.data(), indexOffset, library.indices.data(),
                    library.indices.size() * 2);
    atlas.create(gpu, library, geometry, strips);

    auto align = gpu.properties.limits.minStorageBufferOffsetAlignment;
    stride = (sizeof(batches) + (at + count) * sizeof(uint32_t) + align - 1) & ~(align - 1);
    stream.create(gpu, stride * framesInFlight,
                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                      VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
                  false);
    Binding records = storage(stream, stride), forest = storage(trees);
    params.pixel = {1.f / size.width, 1.f / size.height, float(count), 0};
    params.origin = {float(header.x), float(header.y), 0, 0};
    select.compute(gpu, "stand.comp", {scene, forest, records}, sizeof(params));
    raster.cull = VK_CULL_MODE_NONE;
    branchesPass.graphics(
        gpu, "stand.vert", "stand.frag", raster,
        {scene, forest, records, storage(geometry), texture(strips, gpu.linear), shadow},
        sizeof(params));
    canopy.graphics(gpu, "canopy.vert", "canopy.frag", raster,
                    {scene, forest, records, texture(atlas.surface, gpu.linear),
                     texture(atlas.detail, gpu.linear), shadow},
                    sizeof(params));
}

void Stand::prepare(VkCommandBuffer cmd, uint32_t frame) const {
    const VkDeviceSize offset = frame * stride;
    bufferDependency(cmd, stream, offset, stride, drawStages | compute | updateStages,
                     writes | VK_ACCESS_2_TRANSFER_WRITE_BIT, compute | updateStages,
                     writes | VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdUpdateBuffer(cmd, stream.handle, offset, sizeof(batches), batches.data());
    bufferDependency(cmd, stream, offset, sizeof(batches), updateStages,
                     VK_ACCESS_2_TRANSFER_WRITE_BIT, compute, reads | writes);
    select.bind(cmd, frame, &params);
    vkCmdDispatch(cmd, (count + 127) / 128, 1, 1);
    bufferDependency(cmd, stream, offset, stride, compute | updateStages,
                     writes | VK_ACCESS_2_TRANSFER_WRITE_BIT, drawStages,
                     reads | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT);
}

void Stand::draw(VkCommandBuffer cmd, uint32_t frame) const {
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT16);
    auto issue = [&](const Pass &pass, int begin, int end) {
        pass.bind(cmd, frame, &params);
        for (int i = begin; i < end;) {
            auto n = multi ? end - begin : 1;
            if (!multi) {
                float base = float(batches[i].first);
                vkCmdPushConstants(cmd, pass.layout, pass.stages, 12, 4, &base);
            }
            vkCmdDrawIndexedIndirect(cmd, stream.handle, frame * stride + i * sizeof(Batch), n,
                                     sizeof(Batch));
            i += n;
        }
    };
    issue(branchesPass, 0, draws);
    issue(canopy, draws, draws + 1);
}
} // namespace fly
