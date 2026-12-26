#include "forest.hpp"
#include <cstring>
#include <stdexcept>

namespace fly {
namespace {
constexpr int across = int(regionWidth / pageMetres);
constexpr int gridBias = across / 2;

constexpr uint32_t hash(uint32_t xy) {
    auto z = xy * 0x7feb352du;
    z ^= z >> 16;
    z *= 0x846ca68bu;
    return z ^ (z >> 16);
}

constexpr int model(uint32_t seed, uint32_t features, int lod) {
    // Tall, narrow trees are predominantly conifers. In this initial mix
    // broader crowns favour birch. Both representations agree at every LOD.
    uint32_t h = (features >> 16) & 255u, r = features >> 24;
    auto type = (seed & 255u) < (r > h * 2 ? 170u : 65u) ? 2 : ((seed & 1024u) ? 1 : 0);
    return (type * branches::variants + int((seed >> 12) & 3u)) * branches::levels + lod;
}

constexpr uint32_t key(int x, int y) {
    return uint32_t(x) | uint32_t(y) << 11;
}

constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
} // namespace

void Forest::survey(const Terrain &field) {
    width = field.width * int(gridStep) / pageMetres;
    height = field.height * int(gridStep) / pageMetres;
    origin = field.origin;
    heights = {};
    trees.clear();
    pages.clear();
    bounds.clear();
    int ax = -1, ay = -1;
    for (int y = 0; y < field.height / gridSide; ++y) {
        for (int x = 0; x < field.width / gridSide; ++x) {
            if (field.regions.at(x, y) == Region::olden) {
                ax = x;
                ay = y;
            }
        }
    }
    if (ax < 0) {
        return;
    }
    const auto points = readCrowns();
    bounds.resize(width * height);
    pages.resize(width * height);
    trees.reserve(points.size());
    size_t i = 0;
    while (i < points.size()) {
        const auto id = crownPageId(points[i]);
        int px = int(id % across) + gridBias + ax * across;
        int py = int(id / across) + gridBias + ay * across;
        if (px >= width || py >= height) {
            throw std::runtime_error("Forest outside the region");
        }
        auto &b = bounds[py * width + px];
        auto &p = pages[py * width + px];
        p.first = uint32_t(trees.size());
        b = {4096.f, -128.f};
        do {
            auto c = points[i++];
            // Each 1/16 m sample is the midpoint of 32 engine bins.
            uint32_t x = ((c.x + 2800u * 16u) & 2047u) * 32u + 16u;
            uint32_t y = ((c.y + 1000u * 16u) & 2047u) * 32u + 16u;
            double ex = origin.x + px * pageMetres + double(x) / 512.;
            double ey = origin.y + py * pageMetres + double(y) / 512.;
            double ground = field.elevation(ex, ey);
            if (ground <= .02) {
                continue;
            }
            uint32_t z = uint32_t(std::lround((ground + 128.) * 16.));
            trees.push_back(
                {x | (y << 16), z | (uint32_t(c.height) << 16) | (uint32_t(c.radius) << 24)});
            float h = float(c.height) / 6.f;
            b.minZ = std::min(b.minZ, float(ground) - .1f * h - .25f);
            b.maxZ = std::max(b.maxZ, float(ground) + 1.15f * h + .25f);
        } while (i < points.size() && crownPageId(points[i]) == id);
        p.count = uint32_t(trees.size()) - p.first;
        if (p.count) {
            if (heights.minZ > heights.maxZ) {
                heights = b;
            }
            heights.minZ = std::min(b.minZ, heights.minZ);
            heights.maxZ = std::max(b.maxZ, heights.maxZ);
        }
    }
}

void Forest::create(const Gpu &gpu, const Terrain &field, Binding scene, const Image &shadow,
                    const Image &cloudShade, const Image &scatter, const Image &through,
                    const Image &cloudLayer) {
    survey(field);
    if (trees.empty()) {
        return;
    }
    close.reserve(liveLimit);
    auto library = branches::build();
    int m = 0;
    for (auto &species : library.draw) {
        for (auto &variant : species) {
            for (auto &lod : variant) {
                modelsByType[m++] = lod;
            }
        }
    }
    atlas.upload(gpu, {library.width, library.width}, VK_FORMAT_R8G8B8A8_UNORM,
                 library.atlas.data(), library.atlas.size(), library.mips);
    indexOffset = library.vertices.size() * sizeof(branches::Vertex);
    auto &indices = library.indices;
    batchOffset = indexOffset + indices.size() * 2;
    for (int i = 0; i < batch; ++i) {
        auto v = uint16_t(i * 4);
        for (unsigned j : {0, 1, 2, 2, 1, 3}) {
            indices.push_back(uint16_t(v + j));
        }
    }
    if (indices.size() % 2) {
        indices.push_back(0);
    }
    geometry.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    library.vertices.data(), indexOffset, indices.data(), indices.size() * 2);
    stems.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, trees.data(),
                 trees.size() * sizeof(Tree));
    auto align = gpu.properties.limits.minStorageBufferOffsetAlignment;
    stride = ((trees.size() / batch + pages.size() + liveLimit + 1) * sizeof(Group) + align - 1) &
             ~(align - 1);
    groups.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto vertices = storage(geometry);
    vertices.buffer.range = indexOffset;
    Raster raster{format, VK_FORMAT_D32_SFLOAT, VK_CULL_MODE_NONE};
    auto data = {scene,
                 storage(stems),
                 storage(groups, stride),
                 texture(shadow, gpu.repeat),
                 texture(cloudShade, gpu.repeat),
                 texture(scatter, gpu.linear),
                 texture(through, gpu.linear),
                 texture(cloudLayer, gpu.linear),
                 vertices,
                 texture(atlas, gpu.linear)};
    canopy.graphics(gpu, "forest.vert", "forest.frag", raster, data, sizeof(Packet));
    boughs.graphics(gpu, "boughs.vert", "boughs.frag", raster, data, sizeof(Packet));
}

uint32_t Forest::draw(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Image &hdr,
                      Image &depth) {
    stats = {};
    if (trees.empty()) {
        return 0;
    }
    const auto size = hdr.extent;
    const double aspect = double(size.width) / size.height;
    const float focal = float(.5 * size.height / std::tan(camera.verticalFov * .5));
    const float range = std::clamp(focal * 5.f, 1200.f, 5500.f);
    auto relative = pageEye(origin, camera.eye);
    // Generation quantizes roots at exact multiples of 1/512 m.
    relative.dx -= .5f / 512.f;
    relative.dy -= .5f / 512.f;
    Packet packet{relative, {1.f / size.width, 1.f / size.height, 1.f / focal, range}};
    auto *visible = reinterpret_cast<Group *>(static_cast<char *>(groups.ptr) + stride * frame);
    std::array<uint32_t, models> count{}, start{};
    close.clear();
    PageGrid grid{origin, width, height, bounds, heights};
    forVisiblePages(grid, camera, aspect, range, 10., [&](uint32_t id) {
        const int x = id % width, y = id / width;
        const auto p = pages[id];
        const float ax = float(origin.x + x * pageMetres - camera.eye.x);
        const float ay = float(origin.y + y * pageMetres - camera.eye.y);
        const float dx = std::max(0.f, std::abs(ax + 64.f) - 64.f);
        const float dy = std::max(0.f, std::abs(ay + 64.f) - 64.f);
        const auto b = bounds[id];
        const float dz = float(camera.eye.z) - std::clamp(float(camera.eye.z), b.minZ, b.maxZ);
        if (dx * dx + dy * dy + dz * dz > range * range) {
            return;
        }
        ++stats.pages;
        stats.candidates += p.count;
        uint32_t page = key(x, y);
        for (uint32_t first = 0; first < p.count; first += batch) {
            uint32_t n = std::min<uint32_t>(p.count - first, batch);
            visible[stats.groups++] = {p.first + first, page | (n << 22)};
        }
        if (dx * dx + dy * dy + dz * dz > 155.f * 155.f) {
            return;
        }
        for (uint32_t j = p.first; j < p.first + p.count; ++j) {
            auto t = trees[j];
            auto seed = hash(t.xy);
            float sx = ax + float(t.xy & 65535u) * (1.f / 512);
            float sy = ay + float(t.xy >> 16) * (1.f / 512);
            float sz = float(t.size & 65535u) / 16.f - 128.f - float(camera.eye.z);
            float d2 = sx * sx + sy * sy + sz * sz;
            float limit = 120.f + float(seed >> 27);
            if (d2 >= limit * limit) {
                continue;
            }
            if (close.size() >= liveLimit) {
                throw std::runtime_error("Too many near trees");
            }
            int lod = d2 < 39.f * 39.f ? 0 : d2 < 80.f * 80.f ? 1 : 2;
            auto idModel = model(seed, t.size, lod);
            close.push_back({{j, page}, idModel});
            ++count[idModel];
        }
    });
    if (!stats.groups) {
        return 0;
    }
    auto offset = stats.groups;
    for (int m = 0; m < models; ++m) {
        start[m] = offset;
        offset += count[m];
    }
    auto next = start;
    for (auto &c : close) {
        visible[next[c.model]++] = c.g;
    }
    stats.meshes = uint32_t(close.size());
    beginDrawing(cmd, &hdr, &depth, false);
    if (stats.meshes) {
        boughs.bind(cmd, frame, &packet);
        vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT16);
        for (int lod = 0; lod < branches::levels; ++lod) {
            for (int m = lod; m < models; m += branches::levels) {
                if (count[m]) {
                    auto d = modelsByType[m];
                    vkCmdDrawIndexed(cmd, d.indexCount, count[m], d.firstIndex, int(d.firstVertex),
                                     start[m]);
                    ++stats.draws;
                }
            }
        }
    }
    canopy.bind(cmd, frame, &packet);
    vkCmdBindIndexBuffer(cmd, geometry.handle, batchOffset, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(cmd, 6 * batch, stats.groups, 0, 0, 0);
    ++stats.draws;
    vkCmdEndRendering(cmd);
    return stats.candidates;
}
} // namespace fly
