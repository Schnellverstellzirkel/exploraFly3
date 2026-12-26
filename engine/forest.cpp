#include "forest.hpp"
#include "scene.hpp"
#include <cstring>
#include <stdexcept>

namespace fly {
namespace {
constexpr uint32_t hash(uint32_t xy) {
    auto z = xy * 0x7feb352du;
    z ^= z >> 16;
    z *= 0x846ca68bu;
    return z ^ (z >> 16);
}

constexpr int modelBase(uint32_t seed, uint32_t features) {
    // Tall, narrow trees are predominantly conifers. In this initial mix
    // broader crowns favour birch. Both representations agree at every LOD.
    uint32_t h = (features >> 16) & 255u, r = features >> 24;
    auto type = (seed & 255u) < (r > h * 2 ? 170u : 65u) ? 2 : ((seed & 1024u) ? 1 : 0);
    return (type * branches::variants + int((seed >> 12) & 3u)) * branches::levels;
}

constexpr uint32_t key(int x, int y) {
    return uint32_t(x) | uint32_t(y) << 11;
}

constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr float refFocal = 800.f;
constexpr float baseLimitMin = 120.f;
constexpr float pageNearCutoff = 155.f;
constexpr float lod0Base = 39.f;
constexpr float lod1Base = 80.f;
constexpr float fadeFraction = 0.22f;
constexpr float minFadeMeters = 24.f;
constexpr float rangeFadeRatio = 0.88f;
constexpr float maxScaleRatio = 0.86f;
constexpr size_t closeScratchCap = Forest::liveLimit + Forest::liveLimit / 4;
} // namespace

void Forest::create(const Gpu &gpu, const Terrain &field, Binding scene, const Image &shadow,
                    const Image &cloudShade, const Image &scatter, const Image &through,
                    const Image &cloudLayer, Survey &&cover) {
    if (!field.surveyPath.empty() || (cover.cells[0].empty() && cover.cells[1].empty())) {
        return;
    }
    woodland = std::make_unique<ForestPages>(field, std::move(cover));
    close.reserve(closeScratchCap);
    visiblePages.reserve(1024);
    cutoffScratch.reserve(closeScratchCap);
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
    stems.create(gpu, ForestPages::bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true,
                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    auto align = gpu.properties.limits.minStorageBufferOffsetAlignment;
    static_assert(crown_stream::chunk % batch == 0);
    stride =
        ((ForestPages::capacity / batch + liveLimit) * sizeof(Group) + align - 1) & ~(align - 1);
    groups.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto vertices = storage(geometry);
    vertices.buffer.range = indexOffset;
    Raster raster{format, VK_FORMAT_D32_SFLOAT, VK_CULL_MODE_NONE};
    crowns.create(gpu, library, geometry, atlas);
    auto data = {scene,
                 storage(stems),
                 storage(groups, stride),
                 texture(shadow, gpu.repeat),
                 texture(cloudShade, gpu.repeat),
                 texture(scatter, gpu.linear),
                 texture(through, gpu.linear),
                 texture(cloudLayer, gpu.linear),
                 vertices,
                 texture(atlas, gpu.linear),
                 texture(crowns.surface, gpu.linear),
                 texture(crowns.detail, gpu.linear)};
    canopy.graphics(gpu, "forest.vert", "forest.frag", raster, data, sizeof(Packet));
    boughs.graphics(gpu, "boughs.vert", "boughs.frag", raster, data, sizeof(Packet));
    grove.create(gpu, {1024, 1024}, VK_FORMAT_D16_UNORM,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    casters.create(gpu, groveStride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    projectShade.graphics(gpu, "grove.vert", "grove.frag",
                          {VK_FORMAT_UNDEFINED, VK_FORMAT_D16_UNORM, VK_CULL_MODE_NONE},
                          {scene, storage(stems), storage(casters, groveStride),
                           slot(10, texture(crowns.surface, gpu.linear)),
                           slot(11, texture(crowns.detail, gpu.linear))},
                          sizeof(Packet));
}

bool Forest::prepare(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Uniforms &view,
                     bool enabled) {
    stats = {};
    if (!woodland) {
        return false;
    }
    grove.transition(cmd, sampled);
    if (!enabled) {
        return false;
    }
    auto &stream = *woodland;
    stats.stream = stream.update(frame, camera.eye, static_cast<PackedCrown *>(stems.ptr));
    if (!stats.stream.liveChunks) {
        return false;
    }
    V3 sun = unit(view.sky.sun.xyz());
    V3 x = unit(cross(zenith, sun), east), y = cross(sun, x);
    // 20 m corresponds to exactly 64 texels. Snap along the light
    // axes, including depth, so static shadows cannot crawl during flight.
    auto snap = [&](V3 axis) { return axis * (20. * std::round(dot(axis, camera.eye-Point{}) / 20.)); };
    Point centre = Point{}+snap(x) + snap(y) + snap(sun);
    view.groveCentre = pack(centre - camera.eye, 1.);
    view.groveX = pack(x / 160., 1. / 512.);
    view.groveY = pack(y / 160., 1. / 1024.);
    if (cached && norm2(centre - lastCentre) < .00001 && norm2(sun - lastSun) < 1e-14) {
        return false;
    }
    lastCentre = centre;
    lastSun = sun;
    cached = true;
    Group *records =
        reinterpret_cast<Group *>(static_cast<char *>(casters.ptr) + frame * groveStride);
    // sqrt(160^2 + 160^2 + 256^2) < 342 m. Allow another 42 m
    // for the largest tree, including a steeply tilted projection.
    auto eye = centre - stream.origin;
    int a = int(std::floor(eye.x / pageMetres)), b = int(std::floor(eye.y / pageMetres));
    uint32_t count = 0;
    for (int j = std::max(0, b - 3); j <= std::min(stream.height - 1, b + 3); ++j) {
        for (int i = std::max(0, a - 3); i <= std::min(stream.width - 1, a + 3); ++i) {
            auto bounds = stream.bounds[j * stream.width + i];
            if (bounds.minZ > bounds.maxZ || bounds.minZ > centre.z + 360. ||
                bounds.maxZ < centre.z - 360.) {
                continue;
            }
            double dx = (i + .5) * pageMetres - eye.x, dy = (j + .5) * pageMetres - eye.y;
            auto outside = [&](V3 n, double extent) {
                double d =
                    dx * n.x + dy * n.y + (.5 * (bounds.minZ + bounds.maxZ) - centre.z) * n.z;
                double support = 74. * (std::abs(n.x) + std::abs(n.y)) +
                                 .5 * (bounds.maxZ - bounds.minZ) * std::abs(n.z);
                return std::abs(d) > extent + support;
            };
            if (outside(x, 160.) || outside(y, 160.) || outside(sun, 256.)) {
                continue;
            }
            stream.visit(i, j, [&](crown_stream::Run p) {
                for (unsigned k = 0; k < p.count; k += batch) {
                    records[count++] = {p.first + k,
                                        key(i, j) | (std::min<unsigned>(batch, p.count - k) << 22)};
                }
            });
        }
    }
    auto relative = pageEye(stream.origin, camera.eye);
    relative.dx -= .5f / 512.f;
    relative.dy -= .5f / 512.f;
    Packet packet{relative, {}, {1.f, fadeFraction, minFadeMeters, float(ForestPages::range)}};
    beginDrawing(cmd, nullptr, &grove, true);
    if (count) {
        projectShade.bind(cmd, frame, &packet);
        vkCmdBindIndexBuffer(cmd, geometry.handle, batchOffset, VK_INDEX_TYPE_UINT16);
        vkCmdDrawIndexed(cmd, 6 * batch, count, 0, 0, 0);
    }
    vkCmdEndRendering(cmd);
    grove.transition(cmd, sampled);
    return true;
}

uint32_t Forest::draw(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Image &hdr,
                      Image &depth, const ContactLakes &lakes) {
    if (!woodland) {
        return 0;
    }
    auto &stream = *woodland;
    if (!stats.stream.liveChunks) {
        return 0;
    }
    const auto size = hdr.extent;
    const double aspect = double(size.width) / size.height;
    const float focal = float(.5 * size.height / std::tan(camera.verticalFov * .5));
    const float range = std::clamp(focal * 5.f, 1200.f, float(ForestPages::range));
    // Scale 3D mesh range and LOD thresholds proportionally to focal length
    // so projected screen size stays constant under zoom. Keep a floor of 1.0
    // for wide FOVs (matching the 80..143 m ground stand fade) and leave room
    // below the far impostor range fade-out band.
    const float maxScale = std::max(1.f, (range * maxScaleRatio) / pageNearCutoff);
    const float targetScale = std::clamp(focal / refFocal, 1.f, maxScale);
    const float rangeFadeStart = range * rangeFadeRatio;
    auto relative = pageEye(stream.origin, camera.eye);
    // Generation quantizes roots at exact multiples of 1/512 m.
    relative.dx -= .5f / 512.f;
    relative.dy -= .5f / 512.f;
    auto *visible = reinterpret_cast<Group *>(static_cast<char *>(groups.ptr) + stride * frame);
    std::array<uint32_t, models> count{}, start{};
    close.clear();
    visiblePages.clear();
    PageGrid grid{stream.origin, stream.width, stream.height, stream.bounds, {-128.f, 4096.f}};
    // A visible 128 m page can wrap behind the pilot. Reject the
    // individual near meshes against their oriented camera planes before
    // submitting thousands of triangles per crown. Bounds include trunk,
    // crown and the sub-centimetre earth curvature within the near zone.
    page_detail::Plane frustum[5];
    page_detail::cameraPlanes(camera, aspect, .02, frustum);

    struct Support {
        V3 n;
        double d, radius, height;
    };

    Support planes[5];
    for (int i = 0; i < 5; ++i) {
        auto [n, d] = frustum[i];
        planes[i] = {n, d, 1.5 * std::hypot(n.x, n.y) / 32., (.625 / 6.) * std::abs(n.z)};
    }
    auto intersects = [&](V3 p, uint32_t features) {
        double radius = features >> 24, height = (features >> 16) & 255;
        p.z += height * (.525 / 6.);
        for (auto &plane : planes) {
            if (dot(plane.n, p) + plane.d + radius * plane.radius + height * plane.height < 0.) {
                return false;
            }
        }
        return true;
    };
    const float targetPageCutoff = pageNearCutoff * targetScale;
    const float targetPageCutoff2 = targetPageCutoff * targetPageCutoff;
    forVisiblePages(grid, camera, aspect, range, ForestPages::padding, [&](uint32_t id) {
        const int x = id % stream.width, y = id / stream.width;
        const float ax = float(stream.origin.x + x * pageMetres - camera.eye.x);
        const float ay = float(stream.origin.y + y * pageMetres - camera.eye.y);
        const float dx = std::max(0.f, std::abs(ax + 64.f) - 64.f);
        const float dy = std::max(0.f, std::abs(ay + 64.f) - 64.f);
        const auto b = stream.bounds[id];
        const float dz = float(camera.eye.z) - std::clamp(float(camera.eye.z), b.minZ, b.maxZ);
        const float pageD2 = dx * dx + dy * dy + dz * dz;
        if (pageD2 > range * range) {
            return;
        }
        ++stats.pages;
        uint32_t page = key(x, y);
        stream.visit(x, y, [&](crown_stream::Run p) {
            stats.candidates += p.count;
            for (uint32_t first = 0; first < p.count; first += batch) {
                uint32_t n = std::min<uint32_t>(p.count - first, batch);
                visible[stats.groups++] = {p.first + first, page | (n << 22)};
            }
        });
        if (pageD2 <= targetPageCutoff2) {
            visiblePages.push_back({id, ax, ay, pageD2});
        }
    });
    if (!stats.groups) {
        return 0;
    }
    // Visit candidate pages front-to-back so budget clamping tightens the
    // normalized LOD cutoff radially without dropping a directional sector.
    std::sort(visiblePages.begin(), visiblePages.end(),
              [](const VisiblePage &a, const VisiblePage &b) { return a.d2 < b.d2; });
    float effectiveScale = targetScale;
    bool budgetClamped = false;
    auto clampBudget = [&]() {
        if (close.size() <= liveLimit) {
            return;
        }
        budgetClamped = true;
        cutoffScratch.resize(close.size());
        for (size_t i = 0; i < close.size(); ++i) {
            cutoffScratch[i] = close[i].normDist;
        }
        std::nth_element(cutoffScratch.begin(), cutoffScratch.begin() + liveLimit,
                         cutoffScratch.end());
        effectiveScale = std::min(effectiveScale, cutoffScratch[liveLimit]);
        size_t kept = 0;
        for (size_t i = 0; i < close.size(); ++i) {
            if (close[i].normDist < effectiveScale) {
                close[kept++] = close[i];
            }
        }
        close.resize(kept);
        // Guard against exact floating-point ties at the cutoff boundary.
        if (close.size() > liveLimit) {
            std::sort(close.begin(), close.end(),
                      [](const Close &a, const Close &b) { return a.normDist < b.normDist; });
            close.resize(liveLimit);
        }
    };
    for (const auto &vp : visiblePages) {
        const float activeCutoff = pageNearCutoff * effectiveScale;
        if (vp.d2 > activeCutoff * activeCutoff) {
            break;
        }
        const int x = vp.id % stream.width, y = vp.id / stream.width;
        const uint32_t page = key(x, y);
        stream.visit(x, y, [&](crown_stream::Run p) {
            for (uint32_t j = p.first; j < p.first + p.count; ++j) {
                auto t = stream.trees[j];
                auto seed = hash(t.xy);
                float sx = vp.ax + float(t.xy & 65535u) * (1.f / 512);
                float sy = vp.ay + float(t.xy >> 16) * (1.f / 512);
                float sz = float(t.size & 65535u) / 16.f - 128.f - float(camera.eye.z);
                float d2 = sx * sx + sy * sy + sz * sz;
                float baseLimit = baseLimitMin + float(seed >> 27);
                float limit = baseLimit * effectiveScale;
                if (d2 >= limit * limit) {
                    continue;
                }
                float d = std::sqrt(d2);
                // The distant model uses the survey height. Match it before
                // the LOD switch to keep the root fixed through that switch.
                int offset = stream.rootOffset(x, y, p.source + j - p.first, t, lakes);
                float blendSpan = std::max(32.f, 0.25f * limit);
                float blend = std::clamp((limit - d) / blendSpan, 0.f, 1.f);
                offset = int(std::round(offset * blend * blend * (3.f - 2.f * blend)));
                sz += float(offset) * (1.f / 256.f);
                if (!intersects({sx, sy, sz}, t.size)) {
                    continue;
                }
                // 23 bits suffice for the pool address and 22 for the page.
                // Keep the 16-bit height residual in the spare bits.
                static_assert(ForestPages::capacity <= (1u << 23));
                uint32_t bits = uint16_t(offset);
                close.push_back({{j | (bits << 23), page | ((bits >> 9) << 22)},
                                 d,
                                 d / baseLimit,
                                 modelBase(seed, t.size),
                                 0});
                if (close.size() >= closeScratchCap) {
                    clampBudget();
                }
            }
        });
        if (close.size() > liveLimit) {
            clampBudget();
        }
    }
    clampBudget();
    const float lod0 = lod0Base * effectiveScale;
    const float lod1 = lod1Base * effectiveScale;
    for (auto &c : close) {
        int lod = c.dist < lod0 ? 0 : c.dist < lod1 ? 1 : 2;
        c.model = c.baseModel + lod;
        ++count[c.model];
    }
    stats.lodScale = effectiveScale;
    stats.budgetClamped = budgetClamped;
    Packet packet{relative,
                  {1.f / size.width, 1.f / size.height, 1.f / focal, range},
                  {effectiveScale, fadeFraction, minFadeMeters, rangeFadeStart}};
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
