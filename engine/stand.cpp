#include "stand.hpp"
#include "airfield_survey.hpp"
#include "buffer_dependency.hpp"
#include <algorithm>
#include <bit>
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

static_assert(sizeof(Stand::Tree) == 16 && sizeof(Header) == 24);

uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

uint32_t habit(uint32_t xy, float h, float r) {
    // Classify growth habit by crown spread and height, with a small
    // deterministic scatter where the envelopes overlap.
    uint32_t seed = mix(xy);
    float jitter = float((seed >> 8) & 255u) / 255.f;
    unsigned type = h < 5.4f + 3.1f * jitter ? 0u : (r / h < .25f + .18f * jitter ? 1u : 2u);
    return (seed & ~3u) | type;
}

// Fit the size distribution of trees in the lidar survey as a function
// of the measured woody fraction, then sample outside the survey.
constexpr int extension = 128;
constexpr float pitch = 6.4f;
constexpr int width = 640;
static_assert(int(width * pitch) == 4096);

void extend(std::vector<Stand::Tree> &stand, const HeightMesh &ground,
            std::span<const uint8_t> region, const Header &header) {
    constexpr int n = AirfieldSurvey::valleySide;
    if (region.size() < 4 * n * n) {
        throw std::runtime_error("Missing valley cover");
    }
    auto coverage = [&](float x, float y) {
        // Match the runway-to-UTM map and 6/12 m cells in valley.glsl.
        auto index = [](float offset) {
            return .5f * (n - 1) + (offset + std::clamp(offset, -3072.f, 3072.f)) / 12;
        };
        float a = index(-.65060322f * x + .75941784f * y - 65.1482f);
        float b = index(-.75941784f * x - .65060322f * y + 207.2032f);
        if (a < 0 || a >= n - 1 || b < 0 || b >= n - 1) {
            return 0.f;
        }
        // Interpolating a wooded bank can place trunks in the river.
        // Reject candidate centres on water or predominantly hard ground.
        auto cell = region.data() + 4 * (int(a + .5f) + n * int(b + .5f));
        if (cell[2] >= 51 || cell[1] + cell[2] >= 128) {
            return 0.f;
        }
        auto p = region.data() + 4 * (int(a) + n * int(b));
        auto row = [&](const uint8_t *q) {
            return std::lerp(float(q[0]), float(q[4]), a - int(a));
        };
        return std::lerp(row(p), row(p + 4 * n), b - int(b)) / 255.f;
    };

    // Jitter a candidate inside each 6.4 m cell. Keep neighbouring
    // candidates in the same culling groups and thin the outer edge.
    auto sample = [&](int i, int j) {
        auto key = mix((i + extension) | ((j + extension) << 16));
        int a = int(std::lround((i + .16f + .68f * (key & 65535) / 65535.f) * pitch * 8));
        int b = int(std::lround((j + .16f + .68f * (key >> 16) / 65535.f) * pitch * 8));
        float x = header.x + a / 8.f, y = header.y + b / 8.f;
        float wood = coverage(x, y);
        int outer = std::max({-a, -b, a - 32768, b - 32768});
        float edge = std::clamp((outer / 8.f - 190.f) / (extension * pitch - 190.f), 0.f, 1.f);
        float density = std::min(.82f, 1.03f * wood) * (1 - edge * edge * (3 - 2 * edge));
        if (float(mix(key)) * (1.f / 4294967296.f) >= density) {
            return;
        }

        auto random = mix(key ^ 0x65869275u);
        float u = (random & 65535) / 65535.f, v = (random >> 16) / 65535.f;
        float square = wood * wood, fourth = square * square;
        float spread = 1.85f + 1.13f * wood + 3.99f * fourth * fourth;
        float r = 1.52f + u * (.9f + .9f * wood + u * u * spread);
        float h = 2.85f + 6.35f * v * v + .76f * std::max(0.f, r - 2.8f);
        auto xy = uint32_t(a + 16384) | (uint32_t(b + 16384) << 16);
        auto shape = uint32_t(std::lround(256 * h)) | (uint32_t(std::lround(256 * r)) << 16);
        auto base = float(ground.height(x, y));
        if (!std::isfinite(base) || stand.size() >= 1u << 20) {
            throw std::runtime_error("Invalid valley tree");
        }
        stand.push_back({xy, shape | Stand::Tree::outer, base, habit(xy, h, r)});
    };

    constexpr int block = 16;
    static_assert(width % block == 0 && extension % block == 0);
    for (int j = -extension; j < width + extension; j += block) {
        for (int i = -extension; i < width + extension; i += block) {
            if (i >= 0 && i < width && j >= 0 && j < width) {
                continue;
            }
            for (int y = j; y < j + block; ++y) {
                for (int x = i; x < i + block; ++x) {
                    sample(x, y);
                }
            }
        }
    }
}

// Estimate the diffuse sky hidden by *other* crowns at half height. The
// maximum envelope respects overlapping lobes of the same measured tree.
// Retain the winning index so a solitary crown never darkens itself.
void crownHorizons(std::span<Stand::Tree> stand) {
    // Cover the outer band too. The 2 m grid needs at least 16 more
    // cells on every edge for the maximum accepted radius of 32 m.
    constexpr int pad = 17 + int(extension * pitch * .5f), side = 2048 + 2 * pad;
    constexpr uint32_t mask = (1u << 20) - 1;
    std::vector<uint32_t> top(side * side);
    auto centre = [](const Stand::Tree &t) {
        return pad + (t.coordinate(t.xy) >> 5) + side * (pad + (t.coordinate(t.xy >> 16) >> 5));
    };
    for (unsigned i = 0; i < stand.size(); ++i) {
        const auto &t = stand[i];
        float h = t.height();
        float r = .5f * t.radius(); // in cells
        int c = centre(t);
        float falloff = .32f * h / (r * r);
        for (int y = -int(r); y <= int(r); ++y) {
            for (int x = -int(r); x <= int(r); ++x) {
                int d2 = x * x + y * y;
                if (d2 > r * r) {
                    continue;
                }
                float z = t.base + h - falloff * d2;
                // 12 bits of elevation in eighths of a metre above -192 m.
                uint32_t code = uint32_t(std::clamp(8.f * (z + 192.f), 1.f, 4095.f));
                auto &cell = top[c + x + side * y];
                cell = std::max(cell, (code << 20) | i);
            }
        }
    }
    for (unsigned i = 0; i < stand.size(); ++i) {
        auto &t = stand[i];
        int c = centre(t);
        float z = std::max(0.f, t.base + .5f * t.height() + 192.f);
        auto rise = [&](int delta) {
            unsigned cell = top[c + delta];
            uint32_t code = (cell >> 20) * ((cell & mask) != i);
            return std::max(0.f, code * .125f - z);
        };
        // Integrate the projected hemisphere in eight sectors. The
        // cosine-weighted fraction below elevation a equals sin²(a).
        float blocked = 0;
        for (int ray : {1, -1, side, -side, side - 1, 1 - side, side + 1, -side - 1}) {
            float step2 = std::abs(ray) == 1 || std::abs(ray) == side ? 4.f : 8.f;
            float peak = std::max({rise(ray), .5f * rise(2 * ray), .25f * rise(4 * ray)});
            blocked += peak * peak / (step2 + peak * peak);
        }
        // Species, shape, LOD jitter, yaw and pigment occupy bits 0..26.
        t.seed = (t.seed & 0x07ffffffu) | (uint32_t(blocked * (31.f / 8.f) + .5f) << 27);
    }
}

// The survey preserves 64 m spatial runs. Enclose each block of 128
// identifiers in a single conservative sphere. No sorting or change
// to the indices used by the static shadow pass is needed.
std::vector<F4> envelopes(std::span<const Stand::Tree> trees, V3 origin) {
    std::vector<F4> result;
    result.reserve((trees.size() + 127) / 128);
    while (!trees.empty()) {
        auto block = trees.first(std::min<size_t>(128, trees.size()));
        V3 lo{1e9, 1e9, 1e9}, hi = -lo;
        std::array<F4, 128> volumes;
        size_t used = 0;
        for (auto &t : block) {
            double h = t.height(), r = t.radius();
            auto centre = origin + t.centre();
            lo = {std::min(lo.x, centre.x), std::min(lo.y, centre.y), std::min(lo.z, centre.z)};
            hi = {std::max(hi.x, centre.x), std::max(hi.y, centre.y), std::max(hi.z, centre.z)};
            volumes[used++] = pack(centre, std::sqrt(1.51 * 1.51 * r * r + .63 * .63 * h * h));
        }
        V3 centre = (lo + hi) * .5;
        double radius = 0;
        for (size_t i = 0; i < used; ++i) {
            const auto &v = volumes[i];
            radius = std::max(radius, length(V3{v.x, v.y, v.z} - centre) + v.w);
        }
        // One survey grid unit covers projection and packing roundoff.
        result.push_back(pack(centre, radius + 1. / 16.));
        trees = trees.subspan(used);
    }
    return result;
}

// In the global solar chart a 20 cm bole can fall entirely between
// texels. Index the analytic main stems once, including trees outside
// the camera frustum. The receiver can then filter them at pixel scale.
void indexStems(Buffer &buffer, const Gpu &gpu, const branches::Library &library,
                std::span<const Stand::Tree> trees, V3 origin, V3 light, F4 plane) {
    constexpr int side = 1024;
    constexpr int words = 5, models = branches::speciesCount * branches::variants;
    constexpr int offset = models * 15;
    static_assert(offset == 180); // stem_shadow.glsl
    struct Range {
        int x0, y0, x1, y1;
        std::array<uint32_t, words> record;
        uint32_t model;
    };
    auto pair = [](double x, double y) {
        return std::bit_cast<uint32_t>(std::array<_Float16, 2>{_Float16(x), _Float16(y)});
    };
    auto cell = [&](double x) {
        return std::clamp(int(std::floor(side * (.5 + x * plane.z))), -1, side);
    };
    // One shared profile per species and variant. Scales are relative to
    // the crown radius and height, just as in the actual branch draws.
    std::vector<uint32_t> data(offset + side * side + 1);
    for (int model = 0; model < models; ++model) {
        const auto &s = library.stems[model / branches::variants][model % branches::variants];
        auto out = data.begin() + 15 * model;
        *out++ = pair(s.x, s.y);
        *out++ = pair(s.bendX, s.bendY);
        *out++ = pair(s.fork - s.foot, s.calibre);
        for (auto &limb : s.limbs) {
            *out++ = pair(limb.x, limb.y);
            *out++ = pair(limb.bendX, limb.bendY);
            *out++ = pair(limb.z - s.foot, limb.bendZ);
        }
    }
    std::vector<Range> ranges;
    ranges.reserve(trees.size());
    V3 shear = light / light.z;
    for (const auto &t : trees) {
        const auto &s = library.stems[t.seed & 3u][(t.seed >> 12) & 3u];
        double yaw = ((t.seed >> 16) & 2047u) * (2 * pi / 2048);
        V3 u = t.radius() * V3{std::cos(yaw), std::sin(yaw)};
        V3 v = cross(zenith, u);
        double z = t.base + s.foot * t.height(), rise = (s.fork - s.foot) * t.height();
        V3 base = t.centre() + origin - V3{plane.x, plane.y} - z * shear;
        V3 span = s.x * u + s.y * v - rise * shear, bend = s.bendX * u + s.bendY * v;
        // t(1-t) <= 1/4. Enclose the bend, contact sky occlusion and
        // the sun filter at the coarsest supported receiver footprint.
        double r = s.calibre * t.radius();
        double pad = .25 * length(bend) + std::max(5 * r, 1.4 * r + .62);
        V3 lo{std::min(span.x, 0.) - pad, std::min(span.y, 0.) - pad};
        V3 hi{std::max(span.x, 0.) + pad, std::max(span.y, 0.) + pad};
        Range a{};
        a.model = (t.seed & 3u) * branches::variants + ((t.seed >> 12) & 3u);
        a.record = {std::bit_cast<uint32_t>(float(base.x)), std::bit_cast<uint32_t>(float(base.y)),
                    std::bit_cast<uint32_t>(float(z)), pair(u.x, u.y), pair(t.height(), t.radius())};
        double t0 = .54;
        for (const auto &limb : s.limbs) {
            V3 tip = limb.x * u + limb.y * v - (limb.z - s.foot) * t.height() * shear;
            V3 bow = limb.bendX * u + limb.bendY * v - limb.bendZ * t.height() * shear;
            V3 joint = t0 * (span + (1 - t0) * bend);
            V3 mid = .5 * (joint + tip) + bow;
            t0 += .125;
            double margin = .48 * r + .62;
            lo.x = std::min(lo.x, std::min(tip.x, mid.x) - margin);
            lo.y = std::min(lo.y, std::min(tip.y, mid.y) - margin);
            hi.x = std::max(hi.x, std::max(tip.x, mid.x) + margin);
            hi.y = std::max(hi.y, std::max(tip.y, mid.y) + margin);
        }
        a.x0 = std::max(0, cell(base.x + lo.x));
        a.y0 = std::max(0, cell(base.y + lo.y));
        a.x1 = std::min(side - 1, cell(base.x + hi.x));
        a.y1 = std::min(side - 1, cell(base.y + hi.y));
        if (a.x0 > a.x1 || a.y0 > a.y1) {
            continue;
        }
        ranges.push_back(a);
        for (int j = a.y0; j <= a.y1; ++j) {
            for (int i = a.x0; i <= a.x1; ++i) {
                ++data[offset + j * side + i];
            }
        }
    }
    // Count, prefix, then fill backwards. The first pair of offsets for
    // each cell bounds its list of absolute addresses in this same buffer.
    // The top four bits select the shared profile.
    uint32_t first = uint32_t(data.size());
    for (auto &value : std::span(data).subspan(offset)) {
        if (value > 64) {
            throw std::runtime_error("Overfull woodland shadow cell");
        }
        first += value;
        value = first;
    }
    if (first + words * ranges.size() > gpu.properties.limits.maxStorageBufferRange / 4) {
        throw std::runtime_error("Woodland shadow directory too large");
    }
    data.resize(first + words * ranges.size());
    for (const auto &a : ranges) {
        for (int j = a.y0; j <= a.y1; ++j) {
            for (int i = a.x0; i <= a.x1; ++i) {
                data[--data[offset + j * side + i]] = first | (a.model << 28);
            }
        }
        std::copy(a.record.begin(), a.record.end(), data.begin() + first);
        first += a.record.size();
    }
    buffer.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, data.data(), data.size() * 4);
}

constexpr auto compute = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
constexpr auto writes = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
constexpr auto reads = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
constexpr auto drawStages =
    VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
} // namespace

std::vector<Stand::Tree> Stand::create(const Gpu &gpu, Binding scene, Binding shadow, Raster raster,
                                       VkExtent2D size, const HeightMesh &ground, V3 light, F4 plane,
                                       std::span<const uint8_t> data,
                                       std::span<const uint8_t> region) {
    Header header{};
    if (data.size() >= sizeof(header)) {
        std::memcpy(&header, data.data(), sizeof(header));
    }
    if (std::memcmp(header.magic, "EFSTAND1", 8) || header.size == 0 || header.size > 1u << 20 ||
        data.size() != sizeof(header) + 8 * header.size || header.side != 4096) {
        throw std::runtime_error("Invalid woodland survey");
    }
    count = header.size;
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
        t.seed = habit(t.xy, h, r);
    }
    extend(stand, ground, region, header);
    count = uint32_t(stand.size());
    crownHorizons(stand);
    auto bounds = envelopes(stand, {double(header.x), double(header.y), 0.});
    trees.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                 stand.data(), stand.size() * sizeof(Tree), bounds.data(),
                 bounds.size() * sizeof(F4));
    multi = gpu.multiIndirect && gpu.properties.limits.maxDrawIndirectCount >= draws;
    auto library = branches::build(branches::Habitat::hillCountry);
    indexStems(stems, gpu, library, stand, {double(header.x), double(header.y)}, light, plane);
    strips.upload(gpu, {library.width, library.width}, VK_FORMAT_R8G8B8A8_UNORM,
                  library.atlas.data(), library.atlas.size(), library.mips);
    indexOffset = library.vertices.size() * sizeof(branches::Vertex);
    // Each identifier keeps one local rank word. Each draw keeps
    // one count per block until the exclusive scan overwrites it.
    uint32_t packets = (count + 127) / 128;
    // At most two draws per visible tree, shared across every bin.
    uint32_t words = 3 * count + packets * batches.size();
    for (int model = 0; model < models; ++model) {
        for (int level = 0; level < branches::levels; ++level) {
            auto d = library.draw[model / branches::variants][model % branches::variants][level];
            auto &b = batches[model * branches::levels + level];
            b.command = {d.indexCount, 0, d.firstIndex, int32_t(d.firstVertex), 0};
        }
    }
    auto &quad = batches.back();
    quad.command = {6, 0, uint32_t(library.indices.size()), 0, 0};
    library.indices.insert(library.indices.end(), {0, 1, 2, 2, 1, 3});
    if (library.indices.size() & 1) {
        library.indices.push_back(0);
    }
    geometry.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    library.vertices.data(), indexOffset, library.indices.data(),
                    library.indices.size() * 2);
    atlas.create(gpu, library, geometry, strips);

    auto align = gpu.properties.limits.minStorageBufferOffsetAlignment;
    stride = (sizeof(batches) + words * sizeof(uint32_t) + align - 1) & ~(align - 1);
    stream.create(gpu, stride * framesInFlight,
                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                      VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                  false);
    Binding records = storage(stream, stride), forest = storage(trees);
    params.pixel = {1.f / size.width, 1.f / size.height, float(count), multi ? 0.f : 1.f};
    params.origin = {float(header.x), float(header.y), 0, 0};
    select.compute(gpu, "stand.comp", {scene, forest, records}, sizeof(params));
    prefix.compute(gpu, "stand_prefix.comp", {scene, forest, records}, sizeof(params));
    emit.compute(gpu, "stand_emit.comp", {scene, forest, records}, sizeof(params));
    raster.cull = VK_CULL_MODE_NONE;
    branchesPass.graphics(
        gpu, "stand.vert", "stand.frag", raster,
        {scene, forest, records, storage(geometry), texture(strips, gpu.linear), shadow},
        sizeof(params));
    canopy.graphics(gpu, "canopy.vert", "canopy.frag", raster,
                    {scene, forest, records, texture(atlas.surface, gpu.linear),
                     texture(atlas.detail, gpu.linear), shadow},
                    sizeof(params));
    return stand;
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
    uint32_t packets = (count + 127) / 128;
    vkCmdDispatch(cmd, packets, 1, 1);
    bufferDependency(cmd, stream, offset, stride, compute, writes, compute, reads | writes);
    prefix.bind(cmd, frame, &params);
    vkCmdDispatch(cmd, batches.size(), 1, 1);
    bufferDependency(cmd, stream, offset, stride, compute, writes, compute, reads | writes);
    emit.bind(cmd, frame, &params);
    vkCmdDispatch(cmd, packets, 1, 1);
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
                float base = float(i + 1);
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
