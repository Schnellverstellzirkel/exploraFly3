#include "forest.hpp"
#include "root_plate.hpp"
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

constexpr int modelBase(uint32_t seed, PackedCrown tree) {
    return (int(tree.kind()) * branches::variants + int((seed >> 12) & 3u)) * branches::levels;
}

constexpr uint32_t key(int x, int y) {
    return uint32_t(x) | uint32_t(y) << 11;
}

constexpr uint32_t forestMix(uint32_t seed) {
    uint32_t z = seed * 0x9e3779b1u;
    return z ^ (z >> 16);
}

constexpr float forestNearJitter(uint32_t seed) {
    return float(forestMix(seed) & 255u) * (1.f / 255.f);
}

constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr float refFocal = 800.f;
constexpr float baseLimitMin = 132.f;
constexpr float baseLimitSpan = 48.f;
constexpr float pageNearCutoff = 196.f;
constexpr float lod0EndBase = 40.f;
constexpr float lod1EndBase = 86.f;
constexpr float lod0Ratio = lod0EndBase / baseLimitMin;
constexpr float lod1Ratio = lod1EndBase / baseLimitMin;
constexpr float lodFadeStartRatio = 0.84f;
constexpr float fadeFraction = 0.28f;
constexpr float minFadeMeters = 40.f;
constexpr float maxScaleRatio = 0.86f;
constexpr size_t closeScratchCap = Forest::liveLimit + Forest::liveLimit / 4;
} // namespace

void Forest::create(const Gpu &gpu, const Terrain &field, Binding scene, const Image &shadow,
                    const Image &cloudShade, const Image &scatter, const Image &through,
                    const Image &cloudLayer, Survey &&cover, const Image &ground,
                    const Image &vegetation, const Image &depth, const Image &heights) {
    if (!field.surveyPath.empty() || (cover.cells[0].empty() && cover.cells[1].empty())) {
        return;
    }
    terrain = &field;
    woodland = std::make_unique<ForestPages>(field, std::move(cover));
    substrate.create(gpu);
    close.reserve(closeScratchCap);
    visiblePages.reserve(2048);
    cutoffScratch.reserve(closeScratchCap);
    closeOrder.reserve(liveLimit);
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
    // Reserve 2x liveLimit mesh slots so complementary LOD0<->1 and LOD1<->2
    // cross-fade overlap pairs can never exceed the storage buffer. Append a
    // separate, bounded list for projected buttress roots.
    stride = ((ForestPages::capacity / batch + 2 * liveLimit + 2 * plateLimit + 2 * Sprigs::trees) *
                  sizeof(Group) +
              align - 1) &
             ~(align - 1);
    groups.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto vertices = storage(geometry);
    vertices.buffer.range = indexOffset;
    Raster raster{format, VK_FORMAT_D32_SFLOAT, VK_CULL_MODE_NONE};
    crowns.create(gpu, library, geometry, atlas);
    depthTiles.create(gpu, {(depth.extent.width + 15) / 16, (depth.extent.height + 15) / 16},
                      VK_FORMAT_R32_SFLOAT,
                      VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    reduceDepth.compute(gpu, "forest_depth.comp", {texture(depth, gpu.nearest), output(depthTiles)});
    grove.create(gpu, {groveResolution, groveResolution}, VK_FORMAT_D16_UNORM,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    sprigs.create(gpu, library, scene, storage(stems), storage(groups, stride), vertices);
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
                 texture(crowns.detail, gpu.linear),
                 storage(sprigs.links),
                 storage(sprigs.stream),
                 texture(grove, gpu.repeatNearest),
                 slot(17, texture(vegetation, gpu.linear)),
                 slot(18, texture(depthTiles, gpu.nearest)),
                 slot(19, texture(heights, gpu.linear)),
                 slot(20, texture(ground, gpu.repeat))};
    blendCrowns = gpu.dualSource;
    auto filtered = raster;
    filtered.dualSource = blendCrowns;
    canopy.graphics(gpu, "forest.vert", blendCrowns ? "forest_coverage.frag" : "forest.frag",
                    filtered, data, sizeof(Packet));
    boughs.graphics(gpu, "boughs.vert", "boughs.frag", raster, data, sizeof(Packet));
    auto plates = std::make_unique<branches::RootPlate>();
    plateOffset = sizeof(plates->vertices);
    roots.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                 plates->vertices.data(), plateOffset, plates->indices.data(),
                 sizeof(plates->indices));
    auto stock = storage(roots);
    stock.buffer.range = plateOffset;
    rooted.graphics(gpu, "roots.vert", "roots.frag", raster,
                    {scene, storage(stems), storage(groups, stride), texture(ground, gpu.repeat),
                     stock, slot(8, vertices), slot(9, texture(atlas, gpu.linear))},
                    sizeof(Packet));
    stand.depth.create(gpu, {Stand::side, Stand::side}, VK_FORMAT_D16_UNORM,
                       VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                           VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    stand.transforms.create(gpu, Stand::stride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                            true);
    stand.donors.reserve(Stand::limit);
    stand.cast.graphics(gpu, "branch_shadow.vert", "branch_shadow.frag",
                        {VK_FORMAT_UNDEFINED, VK_FORMAT_D16_UNORM, VK_CULL_MODE_NONE},
                        {storage(stand.transforms, Stand::stride), vertices,
                         texture(atlas, gpu.linear)});
    casters.create(gpu, groveStride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    projectShade.graphics(gpu, "grove.vert", "grove.frag",
                          {VK_FORMAT_UNDEFINED, VK_FORMAT_D16_UNORM, VK_CULL_MODE_NONE},
                          {scene, storage(stems), storage(casters, groveStride),
                           slot(10, texture(crowns.surface, gpu.linear)),
                           slot(11, texture(crowns.detail, gpu.linear))},
                          sizeof(Packet));
}

bool Forest::prepare(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Uniforms &view,
                     bool enabled, const Point *aircraft) {
    stats = {};
    view.forestBed = {};
    if (!woodland) {
        return false;
    }
    grove.transition(cmd, sampled);
    substrate.influence.transition(cmd, sampled);
    if (!enabled) {
        return false;
    }
    auto &stream = *woodland;
    stats.stream = stream.update(frame, camera.eye, static_cast<PackedCrown *>(stems.ptr));
    if (!stats.stream.liveChunks) {
        return false;
    }
    view.forestBed = substrate.update(cmd, frame, stream, camera.eye);
    V3 sun = unit(view.sky.sun.xyz());
    if (sun.z <= 0.01) {
        return false;
    }
    V3 x = unit(cross(zenith, sun), east), y = cross(sun, x);

    // Discrete extent tiers with ±20% hysteresis prevent scale breathing and
    // preserve >95% shadow-map cache hit rates during steady flight.
    struct Tier {
        double halfExtent;
        double depthSpan;
        double snapTexels;
    };
    static constexpr std::array<Tier, 4> tiers{{
        {256., 768., 64.},  // 0.250 m/texel, snap 16 m  (low AGL / treetop skimming)
        {384., 1024., 64.}, // 0.375 m/texel, snap 24 m  (low-mid valley flight)
        {576., 1280., 64.}, // 0.563 m/texel, snap 36 m  (mid-high valley cruise)
        {768., 1536., 64.}, // 0.750 m/texel, snap 48 m  (high altitude overview)
    }};
    static constexpr std::array<double, 3> tierUp{300., 460., 660.};
    static constexpr std::array<double, 3> tierDown{240., 370., 540.};

    // A ground intersection can jump between a ridge and the valley behind
    // it in one frame. In the cockpit cover the entire near field at one
    // fixed texel pitch, independent of head angle and ground clearance.
    int tier = 2;
    Point anchor{};
    if (aircraft) {
        anchor = *aircraft;
        anchor.z = std::clamp(anchor.z, 0., 850.);
    } else {
        // Anchor the orthographic forest shadow volume on the visible terrain ahead
        // of the aircraft rather than at camera.eye in the sky, and adapt its extent
        // via discrete altitude/FOV tiers with hysteresis to prevent texel swimming.
        const double groundHere = terrain ? terrain->ground(camera.eye) : 0.;
        const double aglHere = std::max(0., camera.eye.z - groundHere);
        const V3 fwd = camera.axes.forward;
        const double horizLen = std::hypot(fwd.x, fwd.y);
        const V3 horizDir = horizLen > 1e-4 ? V3{fwd.x / horizLen, fwd.y / horizLen, 0.} : north;

        // Intersect the camera's forward look ray (depressed slightly during level or
        // climbing flight) with the ground heightfield so ridge/valley transitions
        // keep the shadow volume centered squarely on the visible forest floor.
        const double lookSlope = std::min(fwd.z, -0.22);
        const double rayHoriz = std::sqrt(std::max(0., 1. - lookSlope * lookSlope));
        double rayShift = std::clamp(aglHere / std::max(0.22, -lookSlope), 40., 1850.) * horizLen;
        double focusGround = groundHere;
        if (terrain) {
            double t = std::clamp(aglHere / std::max(0.22, -lookSlope), 40., 1850.);
            for (int iter = 0; iter < 5; ++iter) {
                double hDist = t * rayHoriz * horizLen;
                Point probe{camera.eye.x + horizDir.x * hDist, camera.eye.y + horizDir.y * hDist,
                            camera.eye.z + lookSlope * t};
                double g = terrain->ground(probe);
                t = std::clamp(t + (probe.z - g) / std::max(0.35, -lookSlope), 30., 1900.);
            }
            rayShift = std::clamp(t * rayHoriz * horizLen, 0., 1850.);
            focusGround = terrain->ground(
                {camera.eye.x + horizDir.x * rayShift, camera.eye.y + horizDir.y * rayShift, 0.});
        }

        const double halfV = camera.verticalFov * 0.5;
        const double effectiveAlt = std::max(aglHere, std::max(0., camera.eye.z - focusGround) * 0.72);
        const double fovScale = std::clamp(std::tan(halfV) / std::tan(rad(28.)), 0.70, 1.35);
        const double desiredExtent = (180. + effectiveAlt * 0.85) * fovScale;
        tier = lastTier;
        if (tier < 0) {
            tier = desiredExtent < 270. ? 0 : desiredExtent < 415. ? 1 : desiredExtent < 600. ? 2 : 3;
        } else {
            while (tier < 3 && desiredExtent > tierUp[tier]) {
                ++tier;
            }
            while (tier > 0 && desiredExtent < tierDown[tier - 1]) {
                --tier;
            }
        }
        const double halfExtent = tiers[tier].halfExtent;
        const double halfDepth = .5 * tiers[tier].depthSpan;
        // Compute exact ground hit of the lower frustum edge so narrow telephoto
        // FOVs and high-altitude level flight place groveMap squarely on the
        // visible terrain ahead, while keeping immediate foreground covered when low.
        double frustumShift = 0.78 * halfExtent + aglHere * 0.55;
        const double pitch = std::asin(std::clamp(fwd.z, -1., 1.));
        const double bottomAngle = -pitch + halfV;
        if (bottomAngle > 0.18) {
            const double nearGround =
                (bottomAngle < 1.50 ? aglHere / std::tan(bottomAngle) : 0.) * horizLen;
            frustumShift = std::max(frustumShift, nearGround + 0.80 * halfExtent);
        }
        const double maxShift = std::min(
            {frustumShift, 1850., double(ForestPages::range) - halfExtent - halfDepth - 256.});
        const double shift = std::clamp(rayShift, 0., std::max(0., maxShift));
        anchor = {camera.eye.x + horizDir.x * shift, camera.eye.y + horizDir.y * shift, groundHere};
        if (terrain) {
            // Sample focus plus midpoint ground so steep valley walls center cleanly.
            double gFocus = terrain->ground(anchor);
            double gMid = terrain->ground({camera.eye.x + horizDir.x * (0.5 * shift),
                                           camera.eye.y + horizDir.y * (0.5 * shift), 0.});
            anchor.z = std::clamp(0.65 * gFocus + 0.35 * gMid, 0., 850.);
        }

    }
    const double halfExtent = tiers[tier].halfExtent;
    const double depthSpan = tiers[tier].depthSpan;
    const double halfDepth = 0.5 * depthSpan;
    const double xyStep = tiers[tier].snapTexels * (2. * halfExtent / double(groveResolution));
    const double zStep = depthSpan / 64.;

    // Snap along all three light-space axes to exact multiples of shadow-map
    // texels so static tree shadows cannot crawl or shimmer during flight.
    auto snapAxis = [&](V3 axis, double step) {
        return axis * (step * std::round(dot(axis, anchor - Point{}) / step));
    };
    Point centre = Point{} + snapAxis(x, xyStep) + snapAxis(y, xyStep) + snapAxis(sun, zStep);
    view.groveCentre = pack(centre - camera.eye, 1.);
    view.groveX = pack(x / halfExtent, 1. / depthSpan);
    view.groveY = pack(y / halfExtent, 1. / double(groveResolution));
    if (cached && tier == lastTier && norm2(centre - lastCentre) < .00001 &&
        norm2(sun - lastSun) < 1e-14) {
        return false;
    }
    lastCentre = centre;
    lastSun = sun;
    lastTier = tier;
    cached = true;
    Group *records =
        reinterpret_cast<Group *>(static_cast<char *>(casters.ptr) + frame * groveStride);

    // Exact world-space conservative AABB of the orthographic shadow frustum
    // plus maximum crown padding, followed by 3-axis OBB page rejection.
    const double reachX =
        halfExtent * (std::abs(x.x) + std::abs(y.x)) + halfDepth * std::abs(sun.x) + 24.;
    const double reachY =
        halfExtent * (std::abs(x.y) + std::abs(y.y)) + halfDepth * std::abs(sun.y) + 24.;
    const double reachZ =
        halfExtent * (std::abs(x.z) + std::abs(y.z)) + halfDepth * std::abs(sun.z) + 48.;
    auto eye = centre - stream.origin;
    int i0 = std::max(0, int(std::floor((eye.x - reachX) / pageMetres)));
    int i1 = std::min(stream.width - 1, int(std::floor((eye.x + reachX) / pageMetres)));
    int j0 = std::max(0, int(std::floor((eye.y - reachY) / pageMetres)));
    int j1 = std::min(stream.height - 1, int(std::floor((eye.y + reachY) / pageMetres)));
    uint32_t count = 0;
    for (int j = j0; j <= j1 && count < maxGroveGroups; ++j) {
        for (int i = i0; i <= i1 && count < maxGroveGroups; ++i) {
            auto bounds = stream.bounds[j * stream.width + i];
            if (bounds.minZ > bounds.maxZ || bounds.minZ > centre.z + reachZ ||
                bounds.maxZ < centre.z - reachZ) {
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
            if (outside(x, halfExtent) || outside(y, halfExtent) || outside(sun, halfDepth)) {
                continue;
            }
            stream.visit(i, j, [&](crown_stream::Run p) {
                for (unsigned k = 0; k < p.count && count < maxGroveGroups; k += batch) {
                    records[count++] = {p.first + k,
                                        key(i, j) | (std::min<unsigned>(batch, p.count - k) << 22)};
                }
            });
        }
    }
    auto relative = pageEye(stream.origin, camera.eye);
    relative.dx -= .5f / 512.f;
    relative.dy -= .5f / 512.f;
    Packet packet{relative,
                  {},
                  {1.f, fadeFraction, minFadeMeters, 0.f},
                  {lod0Ratio, lod1Ratio, lodFadeStartRatio, baseLimitMin}};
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

// The eye sees only a subset of the trees between a receiver and the sun.
// Extrude the receiver disk toward the sun through the rolling stand. Cache
// the result independent of the view frustum, zoom and leaf drawing budget.
bool Forest::projectStand(VkCommandBuffer cmd, uint32_t frame, Uniforms &view, Point eye,
                          const ContactLakes &lakes) {
    view.standBeam = {};
    if (!woodland) {
        return false;
    }
    stand.depth.transition(cmd, sampled);
    if (!view.forestBed.w || !view.groveCentre.w) {
        return false;
    }
    const auto light = unit(view.sky.sun.xyz());
    const auto x = unit(cross(zenith, light), east), y = cross(light, x);
    constexpr double half = Stand::span / 2., depth = 96., behind = 32.;
    // Each transverse step spans exactly 1/8 of the map. All transforms
    // are formed in doubles before narrowing to the light-relative frame.
    static_assert(Stand::side % Stand::tiles == 0);
    constexpr double step = Stand::span / Stand::tiles;
    auto snap = [&](V3 axis, double pitch) {
        return axis * (pitch * std::round(dot(axis, eye - Point{}) / pitch));
    };
    Point centre = Point{} + snap(x, step) + snap(y, step) + snap(light, 16.);
    auto publish = [&] {
        if (stand.valid) {
            V3 shift = (x * stand.shiftX + y * stand.shiftY) * step;
            view.standBeam = pack(centre - eye - shift, 1. / (half * length(view.groveX.xyz())));
        }
    };
    V3 move = centre - stand.centre;
    bool sameLight = norm2(light - stand.direction) < 1.e-14;
    if (norm2(move) < 1.e-8 && sameLight) {
        publish();
        return false;
    }
    int dx = int(std::round(dot(x, move) / step)), dy = int(std::round(dot(y, move) / step));
    bool full = !stand.valid || !sameLight || std::abs(dot(light, move)) > .001 ||
                std::abs(dx) > 1 || std::abs(dy) > 1;
    stand.centre = centre;
    stand.direction = light;
    stand.donors.clear();
    stand.valid = false;
    auto &pages = *woodland;
    auto base = centre - pages.origin;
    // Every projected point is within 68 m of the cache centre. Include
    // another 12 m for crown spread. At most three pages touch each axis.
    constexpr double reach = 84.;
    auto page = [](double u) { return int(std::floor(u / pageMetres)); };
    int left = std::max(0, page(base.x - reach));
    int right = std::min(pages.width - 1, page(base.x + reach));
    int low = std::max(0, page(base.y - reach));
    int high = std::min(pages.height - 1, page(base.y + reach));
    bool overflow = false;
    for (int j = low; j <= high; ++j) {
        for (int i = left; i <= right; ++i) {
            pages.visit(i, j, [&](crown_stream::Run run) {
                for (uint32_t k = 0; k < run.count; ++k) {
                    auto t = pages.trees[run.first + k];
                    double r = (t.size >> 24) / 32., h = ((t.size >> 16) & 255) / 6.;
                    double u = i * pageMetres + (t.xy() & 65535u) / 512. - base.x;
                    double v = j * pageMetres + (t.xy() >> 16) / 512. - base.y;
                    // The horizontal light axis is independent of root height.
                    double cx = x.x * u + x.y * v;
                    if (std::abs(cx) > half + 1.5 * r) {
                        continue;
                    }
                    int dz = pages.rootOffset(i, j, run.source + k, t, lakes);
                    V3 root{u, v, altitude(uint16_t(t.size)) + dz / 256. - centre.z};
                    V3 mid = root + zenith * (.515 * h);
                    double reachY = 1.5 * r * std::abs(light.z) + .625 * h * std::abs(y.z);
                    double reachZ = 1.5 * r * std::abs(y.z) + .625 * h * std::abs(light.z);
                    double cy = dot(y, mid);
                    if (std::abs(cy) > half + reachY ||
                        std::abs(dot(light, mid) + behind - depth / 2.) > depth / 2. + reachZ) {
                        continue;
                    }
                    if (stand.donors.size() == Stand::limit) {
                        overflow = true;
                        return;
                    }
                    auto seed = hash(t.xy());
                    double angle = ((seed >> 16) & 2047u) * (2. * pi / 2048.);
                    double c = std::cos(angle), s = std::sin(angle);
                    auto row = [&](V3 axis, double bias = 0.) {
                        return pack({r * (c * axis.x + s * axis.y), r * (c * axis.y - s * axis.x),
                                     h * axis.z}, dot(axis, root) + bias);
                    };
                    Stand::Transform transform{row(x / half), row(y / half),
                                               row(light / depth, behind / depth)};
                    // A fixed bough mesh with the same species, variant and yaw
                    // as the eye pass, even when the eye switches mesh levels.
                    auto model = unsigned(modelBase(seed, t)) + 1;
                    F4 bounds{float((cx - 1.5 * r) / half), float((cy - reachY) / half),
                              float((cx + 1.5 * r) / half), float((cy + reachY) / half)};
                    stand.donors.push_back({transform, bounds, model});
                }
            });
        }
    }
    // Keep the existing broad shadows if a stand exceeds the draw budget.
    // A partial page would paint an artificial, moving line across the ground.
    if (overflow || stand.donors.empty()) {
        return false;
    }
    rollStand(cmd, frame, dx, dy, full);
    stand.valid = true;
    publish();
    return true;
}

// Only outer bands have to be redrawn after a step. Each band is one
// tile wide, so it can straddle the texture seam only on its long axis.
// A diagonal step touches at most four rectangles, including wrapped ones.
void Forest::rollStand(VkCommandBuffer cmd, uint32_t frame, int dx, int dy, bool full) {
    constexpr int n = Stand::tiles, side = Stand::side, pitch = side / n;
    stand.shiftX = full ? 0 : (stand.shiftX + dx + n) % n;
    stand.shiftY = full ? 0 : (stand.shiftY + dy + n) % n;
    stand.triangles = 0;
    beginDrawing(cmd, nullptr, &stand.depth, full);
    stand.cast.bind(cmd, frame);
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT16);
    auto dst = reinterpret_cast<Stand::Transform *>(
        static_cast<char *>(stand.transforms.ptr) + frame * Stand::stride);
    unsigned start = 0;
    auto band = [&](int left, int bottom, int right, int top) {
        for (int sy : {stand.shiftY, stand.shiftY - n}) {
            for (int sx : {stand.shiftX, stand.shiftX - n}) {
                int lo = std::max(left, -sx), hi = std::min(right, n - sx);
                int a = std::max(bottom, -sy), b = std::min(top, n - sy);
                if (lo >= hi || a >= b) {
                    continue;
                }
                VkRect2D rect{{(lo + sx) * pitch, (a + sy) * pitch},
                              {unsigned((hi - lo) * pitch), unsigned((b - a) * pitch)}};
                if (!full) {
                    VkClearAttachment zero{VK_IMAGE_ASPECT_DEPTH_BIT, 0, {}};
                    VkClearRect clear{rect, 0, 1};
                    vkCmdClearAttachments(cmd, 1, &zero, 1, &clear);
                    VkViewport vp{float(sx * pitch), float(sy * pitch), side, side, 0, 1};
                    vkCmdSetViewport(cmd, 0, 1, &vp);
                    vkCmdSetScissor(cmd, 0, 1, &rect);
                }
                constexpr float scale = 2.f / n;
                auto hit = [&](F4 bounds) {
                    return bounds.x <= hi * scale - 1.f && bounds.z >= lo * scale - 1.f &&
                           bounds.y <= b * scale - 1.f && bounds.w >= a * scale - 1.f;
                };
                std::array<unsigned, models> counts{}, next{};
                for (auto &tree : stand.donors) {
                    counts[tree.model] += hit(tree.bounds);
                }
                for (int i = 0; i < models; ++i) {
                    next[i] = start;
                    start += counts[i];
                    if (counts[i]) {
                        auto m = modelsByType[i];
                        vkCmdDrawIndexed(cmd, m.indexCount, counts[i], m.firstIndex,
                                         int(m.firstVertex), next[i]);
                        stand.triangles += m.indexCount / 3 * counts[i];
                    }
                }
                for (auto &tree : stand.donors) {
                    if (hit(tree.bounds)) {
                        dst[next[tree.model]++] = tree.projection;
                    }
                }
            }
        }
    };
    if (full) {
        band(0, 0, n, n);
    } else {
        int left = dx < 0, right = n - (dx > 0);
        if (dx) {
            band(dx > 0 ? right : 0, 0, dx > 0 ? n : left, n);
        }
        if (dy) {
            band(left, dy > 0 ? n - 1 : 0, right, dy > 0 ? n : 1);
        }
    }
    vkCmdEndRendering(cmd);
    stand.depth.transition(cmd, sampled);
}

// Build the visible list once. Near trees write material coefficients and
// depth before land lighting. Far canopy layers keep their angular atlas
// and run after land, reusing the same sorted instance stream.
bool Forest::drawBranches(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Image &hdr,
                          Image &depth, const ContactLakes &lakes, bool clear) {
    if (!woodland) {
        return false;
    }
    auto &stream = *woodland;
    if (!stats.stream.liveChunks) {
        return false;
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
    // Advance temporal IGN phase only when TAA sub-pixel jitter is active;
    // reset to 0 for deterministic single-frame captures and camera cuts.
    const bool jittered = camera.offsetX != 0. || camera.offsetY != 0.;
    if (jittered) {
        ditherFrame = (ditherFrame + 1u) & 63u;
    } else {
        ditherFrame = 0u;
    }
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
    const float range2 = range * range;
    const float eyeZ = float(camera.eye.z);
    forVisiblePages(grid, camera, aspect, range, ForestPages::padding, [&](uint32_t id) {
        const int x = id % stream.width, y = id / stream.width;
        const float ax = float(stream.origin.x + x * pageMetres - camera.eye.x);
        const float ay = float(stream.origin.y + y * pageMetres - camera.eye.y);
        const float cx = std::abs(ax + 64.f);
        const float cy = std::abs(ay + 64.f);
        const float dx = std::max(0.f, cx - 64.f);
        const float dy = std::max(0.f, cy - 64.f);
        const auto b = stream.bounds[id];
        const float dz = eyeZ - std::clamp(eyeZ, b.minZ, b.maxZ);
        const float pageD2 = dx * dx + dy * dy + dz * dz;
        if (pageD2 > range2) {
            return;
        }
        ++stats.pages;
        const float maxDx = cx + 64.f;
        const float maxDy = cy + 64.f;
        const float maxDz = std::max(std::abs(b.minZ - eyeZ), std::abs(b.maxZ - eyeZ));
        const float pageMaxD2 = maxDx * maxDx + maxDy * maxDy + maxDz * maxDz;
        visiblePages.push_back({id, ax, ay, pageD2, pageMaxD2});
    });
    if (visiblePages.empty()) {
        return false;
    }
    // Visit near pages first to tighten the 3D mesh budget radially.
    std::sort(visiblePages.begin(), visiblePages.end(),
              [](const VisiblePage &a, const VisiblePage &b) {
                  return a.d2 != b.d2 ? a.d2 < b.d2 : a.maxD2 < b.maxD2;
              });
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
                auto seed = hash(t.xy());
                float sx = vp.ax + float(t.xy() & 65535u) * (1.f / 512);
                float sy = vp.ay + float(t.xy() >> 16) * (1.f / 512);
                float sz = float(t.size & 65535u) / 16.f - 128.f - float(camera.eye.z);
                float d2 = sx * sx + sy * sy + sz * sz;
                float baseLimit = baseLimitMin + baseLimitSpan * forestNearJitter(seed);
                float limit = baseLimit * effectiveScale;
                if (d2 >= limit * limit) {
                    continue;
                }
                float d = std::sqrt(d2);
                // Surveyed roots settle on the packed height before the
                // mesh/impostor fade. Where that survey tapers off, both
                // draws follow the same 2.5 m ground cache through the fade.
                float fadeSpan = std::max(minFadeMeters, limit * fadeFraction);
                float fadeStart = std::max(0.f, limit - fadeSpan);
                float rootStart = 0.55f * fadeStart;
                bool synthetic = (t.site & PackedCrown::middle) == 0;
                int offset = 0;
                if (d < fadeStart || (synthetic && d < 300.f)) {
                    offset = stream.rootOffset(x, y, p.source + j - p.first, t, lakes);
                    if (d > rootStart) {
                        float scale = (fadeStart - d) / std::max(1.f, fadeStart - rootStart);
                        if (synthetic) {
                            scale = std::max(scale, (300.f - d) / 64.f);
                        }
                        float blend = std::clamp(scale, 0.f, 1.f);
                        offset = int(std::round(offset * blend * blend * (3.f - 2.f * blend)));
                    }
                }
                sz += float(offset) * (1.f / 256.f);
                if (!intersects({sx, sy, sz}, t.size)) {
                    continue;
                }
                // 23 bits suffice for the pool address, 22 for the page, and 16 for
                // the signed height residual. Bits 29..30 of key carry the LOD index.
                static_assert(ForestPages::capacity <= (1u << 23));
                uint32_t bits = uint16_t(offset);
                float height = float((t.size >> 16) & 255u) * (1.f / 6);
                float radius = float(t.size >> 24) * (1.f / 32);
                float lateral = std::max(0.f, std::sqrt(sx * sx + sy * sy) - 1.5f * radius);
                float vertical = std::max({0.f, sz, -sz - 1.125f * height});
                close.push_back({{j | (bits << 23), page | ((bits >> 9) << 22)},
                                 d,
                                 d / baseLimit,
                                 baseLimit,
                                 modelBase(seed, t),
                                 lateral * lateral + vertical * vertical});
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
    // Skip pages wholly inside the pure mesh zone. For blended silhouettes,
    // draw distant pages first so the neighbouring canopy shows through a
    // fractional fringe. Depth writes still select the nearest covered stem.
    // Opaque fallback retains front-to-back submission for early depth tests.
    const float minLimit = baseLimitMin * effectiveScale;
    const float minFadeSpan = std::max(minFadeMeters, minLimit * fadeFraction);
    const float minFadeStart = std::max(0.f, minLimit - minFadeSpan);
    const float pure3dRadius = std::max(0.f, minFadeStart - 0.5f);
    const float pure3dD2 = pure3dRadius * pure3dRadius;
    for (size_t i = 0, nPages = visiblePages.size(); i < nPages; ++i) {
        const auto &vp = visiblePages[blendCrowns ? nPages - 1 - i : i];
        if (vp.maxD2 < pure3dD2) {
            continue;
        }
        const int x = vp.id % stream.width, y = vp.id / stream.width;
        const uint32_t page = key(x, y);
        // Generated rows run south to north. Choose the farther end from
        // the eye position so looking east or west cannot flip a whole view.
        const bool reverseRuns = blendCrowns ? vp.ay + 64.f > 0.f : camera.axes.forward.y < 0.;
        stream.visit(x, y, [&](crown_stream::Run p) {
            if (!p.count) {
                return;
            }
            stats.candidates += p.count;
            if (!reverseRuns) {
                for (uint32_t first = 0; first < p.count; first += batch) {
                    uint32_t n = std::min<uint32_t>(p.count - first, batch);
                    visible[stats.groups++] = {p.first + first, page | (n << 22)};
                }
            } else {
                const uint32_t last = ((p.count - 1u) / batch) * batch;
                for (uint32_t first = last;; first -= batch) {
                    uint32_t n = std::min<uint32_t>(p.count - first, batch);
                    // Bit 31 reverses the stem indices inside this batch.
                    uint32_t address = (p.first + first) | (blendCrowns ? 0x80000000u : 0u);
                    visible[stats.groups++] = {address, page | (n << 22)};
                    if (first == 0) {
                        break;
                    }
                }
            }
        });
    }
    // Keep 3D LOD0 micro-triangle density angularly consistent above 1080p (unchanged at <=1080p
    // and still scaling linearly with telephoto FOV zoom), while leaving LOD1 and the 3D <-> impostor
    // transition boundary completely untouched.
    const float resScale = std::max(1.f, float(size.height) / 1080.f);
    const float activeLod0Ratio = lod0Ratio / resScale;
    uint32_t totalMeshInstances = 0;
    // O(N) 256-bin radial front-to-back counting sort of close 3D trees (zero heap alloc, ~5 us).
    const float maxCloseDist = std::max(1.f, (baseLimitMin + baseLimitSpan) * effectiveScale);
    const float invBinScale = 255.f / maxCloseDist;
    std::array<uint32_t, 257> binOffset{};
    for (const auto &c : close) {
        const uint32_t bin = std::min<uint32_t>(255u, uint32_t(c.dist * invBinScale));
        ++binOffset[bin + 1];
        float limit = c.baseLimit * effectiveScale;
        float l0End = limit * activeLod0Ratio;
        float l1End = limit * lod1Ratio;
        float l0Start = l0End * lodFadeStartRatio;
        float l1Start = l1End * lodFadeStartRatio;
        if (c.dist < l0End) {
            ++count[c.baseModel + 0];
            ++totalMeshInstances;
        }
        if (c.dist > l0Start && c.dist < l1End) {
            ++count[c.baseModel + 1];
            ++totalMeshInstances;
        }
        if (c.dist > l1Start) {
            ++count[c.baseModel + 2];
            ++totalMeshInstances;
        }
    }
    for (int b = 1; b <= 256; ++b) {
        binOffset[b] += binOffset[b - 1];
    }
    closeOrder.resize(close.size());
    std::array<uint32_t, 256> binCursor{};
    std::copy_n(binOffset.begin(), 256, binCursor.begin());
    for (uint32_t i = 0; i < uint32_t(close.size()); ++i) {
        const uint32_t bin = std::min<uint32_t>(255u, uint32_t(close[i].dist * invBinScale));
        closeOrder[binCursor[bin]++] = i;
    }
    stats.lodScale = effectiveScale;
    stats.budgetClamped = budgetClamped;
    Packet packet{relative,
                  {1.f / size.width, 1.f / size.height, 1.f / focal, range},
                  {effectiveScale, fadeFraction, minFadeMeters, float(ditherFrame)},
                  {activeLod0Ratio, lod1Ratio, lodFadeStartRatio, baseLimitMin}};
    auto offset = stats.groups;
    for (int m = 0; m < models; ++m) {
        start[m] = offset;
        offset += count[m];
    }
    auto next = start;
    // Partition LOD0 into 4 radial front-to-back rings (and LOD1 into 2 rings) across all 12
    // species/variant models so close foreground birches/pines populate Hi-Z before rear spruces.
    // Thresholds align to counting-sort bin boundaries so ring spans are strictly monotonic.
    constexpr int lod0Rings = 4;
    constexpr int lod1Rings = 2;
    constexpr int modelVariants = branches::speciesCount * branches::variants;
    static_assert(modelVariants * branches::levels == Forest::models);
    std::array<std::array<uint32_t, modelVariants>, lod0Rings> ringCount0{};
    std::array<std::array<uint32_t, modelVariants>, lod1Rings> ringCount1{};
    const uint32_t bin0a = std::min<uint32_t>(255u, uint32_t(activeLod0Ratio * 0.32f * 255.f));
    const uint32_t bin0b = std::min<uint32_t>(255u, uint32_t(activeLod0Ratio * 0.56f * 255.f));
    const uint32_t bin0c = std::min<uint32_t>(255u, uint32_t(activeLod0Ratio * 0.78f * 255.f));
    const uint32_t bin1a = std::min<uint32_t>(255u, uint32_t(lod1Ratio * 0.62f * 255.f));
    float reach = std::clamp(.035f * focal, 20.f, 128.f);
    auto seats = visible + (stride / sizeof(Group) - 2 * Sprigs::trees);
    uint32_t spanLength = 0;
    float shootReach = std::min(57.f, .015f * focal + 2.f);
    for (uint32_t idx : closeOrder) {
        const auto &c = close[idx];
        const uint32_t bin = std::min<uint32_t>(255u, uint32_t(c.dist * invBinScale));
        float limit = c.baseLimit * effectiveScale;
        float l0End = limit * activeLod0Ratio;
        float l1End = limit * lod1Ratio;
        float l0Start = l0End * lodFadeStartRatio;
        float l1Start = l1End * lodFadeStartRatio;
        const int mv = c.baseModel / branches::levels;
        auto first = c.g;
        float jointReach = std::min(reach, l0Start);
        if (c.dist < jointReach && stats.plates < plateLimit) {
            uint32_t page = c.g.key & 0x3fffffu;
            uint32_t index = c.g.first & 0x7fffffu;
            uint32_t room = stream.rootingRoom(page & 2047u, page >> 11, stream.trees[index]);
            if (room > 16u) {
                // The attachment and the parent stem must use exactly the same
                // quantized vertical correction, even on a steep grade.
                auto norm = uint32_t(c.dist / jointReach * 1023.f + .5f);
                auto dz = (c.g.first >> 23) | ((c.g.key >> 22) << 9);
                visible[offset + stats.plates + plateLimit] = {
                    modelsByType[c.baseModel].firstVertex, dz};
                first.key |= 1u << 31;
                visible[offset + stats.plates++] = {index | (room << 23), page | (norm << 22)};
            }
        }
        if (c.dist < l0End) {
            // The first three LOD codes are regular meshes. The fourth
            // points at a near-tree record retaining every packed bit of
            // the original root. Release the slot before parent LOD fade.
            // Needles resolve later than broad leaves. Limit the socket
            // scan to their own optical range before spending a tree slot.
            float detailReach = mv < branches::birch * branches::variants
                                    ? std::min(shootReach, .014f * focal + 2.f)
                                    : shootReach;
            if (c.canopyGap < detailReach * detailReach && c.dist < l0Start &&
                stats.selected < Sprigs::trees) {
                auto span = sprigs.spans[mv];
                uint32_t index = stats.selected++;
                seats[2 * index] = first;
                seats[2 * index + 1] = {span.start, span.count};
                spanLength = std::max(spanLength, span.count);
                first = {index, 3u << 29};
            }
            visible[next[c.baseModel + 0]++] = first;
            const int ring = (bin >= bin0a) + (bin >= bin0b) + (bin >= bin0c);
            ++ringCount0[ring][mv];
        }
        if (c.dist > l0Start && c.dist < l1End) {
            visible[next[c.baseModel + 1]++] = {c.g.first, c.g.key | (1u << 29)};
            const int ring = bin >= bin1a ? 1 : 0;
            ++ringCount1[ring][mv];
        }
        if (c.dist > l1Start) {
            visible[next[c.baseModel + 2]++] = {c.g.first, c.g.key | (2u << 29)};
        }
    }
    stats.meshes = totalMeshInstances;
    projection = packet;
    // Only the canopy pass uses this copy. Jittered observations integrate
    // across frames, so each uses a narrower silhouette filter.
    projection.meshLod.x = jittered ? .5f : 1.f;
    // Opaque terrain and aircraft depth is still sampled here. Reuse it before
    // the first branch draw, even when only the atlas is visible. Skip the
    // full-screen read below 1024 groups or one 32-tree group per eight
    // tiles. Short lists seldom repay the dispatch, even in a small view.
    auto tiles = depthTiles.extent;
    if (stats.groups >= 1024 && 8 * stats.groups >= tiles.width * tiles.height) {
        depthTiles.transition(cmd, storeOnly);
        reduceDepth.bind(cmd, frame);
        vkCmdDispatch(cmd, tiles.width, tiles.height, 1);
        depthTiles.transition(cmd, sampled);
        projection.meshLod.y = 1.f / tiles.width;
        projection.meshLod.z = 1.f / tiles.height;
    } else {
        projection.meshLod.y = 0.f;
        if (!depthTiles.use.stage) {
            depthTiles.transition(cmd, sampled);
        }
    }
    if (!stats.meshes) {
        return false;
    }
    if (stats.selected) {
        sprigs.prepare(cmd, frame, &packet, stats.selected, spanLength);
    }
    beginDrawing(cmd, &hdr, &depth, false, {}, clear);
    if (stats.selected) {
        sprigs.draw(cmd, frame, &packet);
        ++stats.draws;
    }
    if (stats.plates) {
        auto setup = packet;
        setup.pixel.x = float(plateLimit);
        setup.pixel.w = float(branches::RootPlate::forms);
        rooted.bind(cmd, frame, &setup);
        vkCmdBindIndexBuffer(cmd, roots.handle, plateOffset, VK_INDEX_TYPE_UINT16);
        vkCmdDrawIndexed(cmd, branches::RootPlate::indexCount, stats.plates, 0, 0, offset);
        ++stats.draws;
    }
    boughs.bind(cmd, frame, &packet);
    vkCmdBindIndexBuffer(cmd, geometry.handle, indexOffset, VK_INDEX_TYPE_UINT16);
    std::array<uint32_t, modelVariants> cursor{};
    for (int mv = 0; mv < modelVariants; ++mv) {
        cursor[mv] = start[mv * branches::levels + 0];
    }
    for (int ring = 0; ring < lod0Rings; ++ring) {
        for (int mv = 0; mv < modelVariants; ++mv) {
            if (uint32_t n = ringCount0[ring][mv]) {
                auto d = modelsByType[mv * branches::levels + 0];
                vkCmdDrawIndexed(cmd, d.indexCount, n, d.firstIndex, int(d.firstVertex),
                                 cursor[mv]);
                cursor[mv] += n;
                ++stats.draws;
            }
        }
    }
    for (int mv = 0; mv < modelVariants; ++mv) {
        cursor[mv] = start[mv * branches::levels + 1];
    }
    for (int ring = 0; ring < lod1Rings; ++ring) {
        for (int mv = 0; mv < modelVariants; ++mv) {
            if (uint32_t n = ringCount1[ring][mv]) {
                auto d = modelsByType[mv * branches::levels + 1];
                vkCmdDrawIndexed(cmd, d.indexCount, n, d.firstIndex, int(d.firstVertex),
                                 cursor[mv]);
                cursor[mv] += n;
                ++stats.draws;
            }
        }
    }
    for (int m = 2; m < models; m += branches::levels) {
        if (count[m]) {
            auto d = modelsByType[m];
            vkCmdDrawIndexed(cmd, d.indexCount, count[m], d.firstIndex, int(d.firstVertex),
                             start[m]);
            ++stats.draws;
        }
    }
    vkCmdEndRendering(cmd);
    return true;
}

bool Forest::drawCanopy(VkCommandBuffer cmd, uint32_t frame, Image &hdr, Image &depth,
                        float density, float clearanceSquared) {
    if (stats.groups) {
        projection.support = {.1f / density, clearanceSquared, float(CrownRange::morphReach)};
        beginDrawing(cmd, &hdr, &depth, false);
        canopy.bind(cmd, frame, &projection);
        vkCmdBindIndexBuffer(cmd, geometry.handle, batchOffset, VK_INDEX_TYPE_UINT16);
        vkCmdDrawIndexed(cmd, 6 * batch, stats.groups, 0, 0, 0);
        ++stats.draws;
        vkCmdEndRendering(cmd);
    }
    return stats.groups != 0;
}
} // namespace fly
