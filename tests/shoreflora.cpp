#include "shoreflora.hpp"
#include "shoreflora_mesh.hpp"
#include "shoreflora_bush.hpp"
#include "scene.hpp"
#include "lanes.hpp"
#include "erosion.hpp"
#include "branches_private.hpp"
#include <bitset>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <map>
#include <vector>

using namespace fly;

namespace {
constexpr VkExtent2D dims{127, 83};
constexpr int syntheticSide = 96;
constexpr auto stride = sceneStride;

struct Instance {
    F4 root;
    uint32_t t, n, seed, cover;
};

static_assert(sizeof(Instance) == 32);

struct Header {
    VkDrawIndexedIndirectCommand rocks;
    VkDrawIndirectCommand shadows;
    VkDrawIndexedIndirectCommand shrubs;
    uint32_t flags, unused;
    VkDrawIndexedIndirectCommand shoots;
    uint32_t batches[shore::shootBatches];
};

static_assert(sizeof(Header) == shore::firstInstanceByte);

void require(bool condition, const char *reason) {
    if (!condition) {
        throw std::runtime_error(reason);
    }
}

void fill(VkCommandBuffer cmd, Image &img, F4 v) {
    VkClearColorValue c{{v.x, v.y, v.z, v.w}};
    img.transition(cmd, copyTo);
    vkCmdClearColorImage(cmd, img.handle, copyTo.layout, &c, 1, &img.range);
    img.transition(cmd, sampled);
}

void snapshot(VkCommandBuffer cmd, const Buffer &src, Buffer &dst, uint32_t frame) {
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_CLEAR_BIT |
                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
    VkBufferCopy region{shore::streamStride * frame, 0, shore::streamStride};
    vkCmdCopyBuffer(cmd, src.handle, dst.handle, 1, &region);
    b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    vkCmdPipelineBarrier2(cmd, &d);
}

double rnd(int i, int j) {
    return .625 * std::sin(.63 * i + .91 * j);
}

struct Fixture {
    const Gpu &gpu;
    Terrain f, reference;
    std::vector<uint8_t> support;
    Tiles tiles;
    Image veil, foliage, hdr, depth, heights, survey, stone, shadow, climate, mask, scatter,
        through, grass;
    Buffer buildingTable, masks, pixels, instances, uniforms, laneTable, gradeTable;
    ShoreFlora render;
    bool enableShrubs, useBuilding;
    std::array<uint16_t, syntheticSide * syntheticSide> samples;
    static constexpr double centre = syntheticSide * 5.;
    static constexpr VkImageUsageFlags rw =
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;

    Fixture(const Gpu &device, bool enable = true, bool building = false)
        : gpu(device), enableShrubs(enable), useBuilding(building) {
        reference.width = reference.height = syntheticSide;
        support.resize(syntheticSide * syntheticSide);
        f.width = f.height = gridSide;
        f.origin = {-.125, 1.375, 0};
        tiles.trees.resize(1);
        auto &nodes = tiles.trees.front().nodes;
        nodes.resize(87381, Range{2049, 32000});
        heights.create(gpu, {syntheticSide, syntheticSide}, VK_FORMAT_R16_UNORM, rw);
        for (auto *img : {&survey, &stone, &shadow, &climate, &mask, &veil}) {
            img->create(gpu, {1, 1}, VK_FORMAT_R8G8B8A8_UNORM, rw);
        }
        for (auto *img : {&scatter, &through}) {
            img->create(gpu, {1, 1}, VK_FORMAT_R8G8B8A8_UNORM, rw, 1, 2);
        }
        grass.create(gpu, {1, 1}, VK_FORMAT_R8G8B8A8_UNORM, rw, 1, 1, 3);
        hdr.create(gpu, dims, VK_FORMAT_R16G16B16A16_SFLOAT,
                   VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        depth.create(gpu, dims, VK_FORMAT_D32_SFLOAT,
                     rw | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        instances.create(gpu, shore::streamStride, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        pixels.create(gpu, 8 * dims.width * dims.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        uniforms.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        // The second region contains a five metre track centred along
        // y=480 m. All four neighbouring lane cells see the segment.
        std::vector<uint32_t> laneRoots(lanes::roots + 16);
        for (unsigned slot : {10u, 11u, 14u, 15u}) {
            laneRoots[(lanes::rootSide + 3) * lanes::rootSide + 3] |= 65536u << slot;
            laneRoots[lanes::roots + slot] = uint32_t(laneRoots.size() / 2) << 8 | 1u;
            unsigned y = slot >= 12 ? 512 : 1536;
            laneRoots.push_back(128u | y << 11 | 100u << 22);
            laneRoots.push_back(1920u | y << 11);
        }
        laneTable.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, laneRoots.data(),
                         laneRoots.size() * 4);
        if (building) {
            // A 10 x 10 m roof spanning all four cells around the fixture origin.
            std::vector<uint32_t> words(35, 0);
            words[0] = 3u | (3u << 16u);
            words[1] = 1u | (1u << 16u);
            words[2] = 18;
            words[18] = 19;
            for (unsigned slot : {10u, 11u, 14u, 15u}) {
                words[19 + slot] = uint32_t(words.size()) << 8u | 1u;
                auto offset = [](bool negative) { return uint16_t(negative ? -4096 : 4096); };
                uint32_t centreX = offset(slot & 1u), centreY = offset(slot & 4u);
                words.push_back(centreX | (centreY << 16));
                words.push_back(32767);
                words.push_back(1280u | (1280u << 16u));
            }
            buildingTable.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, words.data(),
                                 words.size() * 4);
        }
        if (enable) {
            branches::Library atlas;
            branches::detail::makeAtlas(atlas);
            foliage.upload(gpu, {atlas.width, atlas.width}, VK_FORMAT_R8G8B8A8_UNORM,
                           atlas.atlas.data(), atlas.atlas.size(), atlas.mips);
            masks.create(gpu,
                         shore::maskColumns * shore::maskRows * shore::maskSide * shore::maskSide,
                         VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        }
        auto empty = Grades{}.payload();
        gradeTable.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, empty.data(),
                          empty.size_bytes());
        render.create(gpu, uniform(uniforms, stride), heights, mask, survey, stone, climate, shadow,
                      shadow, scatter, through, depth, laneTable, gradeTable, grass,
                      enable ? &foliage : nullptr, nullptr, building ? &buildingTable : nullptr,
                      enable ? &veil : nullptr);
        auto cmd = gpu.begin();
        fill(cmd, veil, {0, 0, 1, .5f});
        fill(cmd, stone, {.51f, .50f, .50f, .58f});
        fill(cmd, shadow, {0, 0, 0, 0});
        fill(cmd, climate, {.5f, .5f, .85f, .36f});
        fill(cmd, scatter, {0, 0, 0, 0});
        fill(cmd, through, {1, 1, 1, 1});
        fill(cmd, grass, {});
        gpu.finish(cmd);
    }

    void terrain(double altitude0, double slope) {
        for (int j = 0; j < syntheticSide; ++j) {
            for (int i = 0; i < syntheticSide; ++i) {
                double h = altitude0 + slope * (i * 10. - centre);
                if (slope != 0.) {
                    h += rnd(i, j);
                }
                samples[j * syntheticSide + i] =
                    uint16_t(std::clamp(std::round((h + 128.) * 16.), 0., 65535.));
            }
        }
        reference.values.assign(samples.begin(), samples.end());
        Buffer stage;
        stage.create(gpu, sizeof samples, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
        memcpy(stage.ptr, samples.data(), sizeof samples);
        auto cmd = gpu.begin();
        heights.transition(cmd, copyTo);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {syntheticSide, syntheticSide, 1};
        vkCmdCopyBufferToImage(cmd, stage.handle, heights.handle, copyTo.layout, 1, &copy);
        heights.transition(cmd, sampled);
        gpu.finish(cmd);
    }

    double surface(double x, double y) const {
        // Independent, triangle-by-triangle reference, evaluating the four
        // finest-grid corners and the triangle barycentrics separately.
        auto vertex = [&](double u, double v) { return erosion::height(reference, u, v, support); };
        double u = std::floor(x / 2.5) * 2.5, v = std::floor(y / 2.5) * 2.5;
        double a = (x - u) / 2.5, b = (y - v) / 2.5;
        double z = vertex(u, v) * (1. - std::max(a, b)) + vertex(u + 2.5, v + 2.5) * std::min(a, b);
        return z + (a > b ? vertex(u + 2.5, v) : vertex(u, v + 2.5)) * std::abs(a - b);
    }

    using Keys = std::map<std::pair<int, int>, uint32_t>;

    Keys run(const char *label, int frame, double h, F4 cover = {}, float lake = 0.,
             double offset = 0., bool flat = false, bool roads = false, bool bushes = false,
             double sunAngle = 48., double above = 17., bool cloud = false) {
        Camera camera{f.origin + V3{centre + offset, centre + offset * .43, h + above},
                      orientation(.1, rad(-90)), rad(62)};
        Uniforms scene{};
        scene.sky = {camera.lens(double(dims.width) / dims.height),
                     pack(orientation(.41, rad(sunAngle)).forward),
                     {1.8f, 1.75f, 1.6f, 0},
                     {.52f, .61f, .72f, 0}};
        scene.grid = relativeGrid(f, camera.eye);
        if (cloud) {
            scene.weather.w = 1.;
        }
        std::fill(support.begin(), support.end(), uint8_t(std::round(lake * 255)));
        scene.breeze = {8.f, 4.f, 216.f, 8.f};
        if (roads) {
            scene.regions.set(0, 0, Region::olden);
        }
        scene.grid.anchor.z = scene.grid.anchor.w = 1.f / syntheticSide;
        std::memcpy(static_cast<char *>(uniforms.ptr) + frame * stride, &scene, sizeof scene);
        auto cmd = gpu.begin();
        fill(cmd, survey, cover);
        fill(cmd, mask, {lake, 0, 0, 0});
        hdr.transition(cmd, copyTo);
        VkClearColorValue background{{.25f, .25f, .25f, 17.f}};
        vkCmdClearColorImage(cmd, hdr.handle, copyTo.layout, &background, 1, &hdr.range);
        depth.transition(cmd, copyTo);
        VkClearDepthStencilValue z{float(.1 / above), 0};
        vkCmdClearDepthStencilImage(cmd, depth.handle, copyTo.layout, &z, 1, &depth.range);
        depth.transition(cmd, sampled);
        uint32_t groups = render.prepare(cmd, frame, f, tiles, camera, dims, 128.);
        require(groups > 0 && groups <= shore::jobLimit, "workgroup count");
        render.draw(cmd, frame, hdr, depth);
        if (bushes) {
            auto &shadowMasks = render.canopy;
            shadowMasks.transition(cmd, copyFrom);
            VkBufferImageCopy copy{};
            copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            copy.imageExtent = {shadowMasks.extent.width, shadowMasks.extent.height, 1};
            vkCmdCopyImageToBuffer(cmd, shadowMasks.handle, copyFrom.layout, masks.handle, 1,
                                   &copy);
            shadowMasks.transition(cmd, sampled);
        }
        hdr.readback(cmd, pixels);
        snapshot(cmd, render.stream, instances, frame);
        gpu.finish(cmd);
        auto header = static_cast<const Header *>(instances.ptr);
        uint32_t rocks = header->rocks.instanceCount;
        uint32_t plants = header->shrubs.instanceCount;
        uint32_t count = rocks + plants;
        require(header->rocks.indexCount == shore::shapeIndices &&
                    header->shrubs.indexCount == (enableShrubs ? shore::bushIndices : 0u) &&
                    (plants > 0) == bushes && count == header->shadows.instanceCount &&
                    header->shadows.vertexCount == 6 && count <= groups * shore::candidates &&
                    count <= shore::maxInstances,
                "indirect payload");
        std::bitset<shore::maskColumns * shore::maskRows> occupied;
        unsigned companions = 0;
        std::bitset<3> bankPieces;
        double area = 0.;
        Keys cells;
        double worst = 0.;
        auto item = reinterpret_cast<const Instance *>(header + 1);
        for (uint32_t i = 0; i < count; ++i) {
            auto &a = item[i < rocks ? i : shore::maxInstances - 1 - (i - rocks)];
            if (i >= rocks && (a.cover >> 24u) && (a.cover & 0xff00u)) {
                unsigned slot = (a.seed >> 4) & 2047u;
                require(!occupied.test(slot), "shadow map collision");
                occupied.set(slot);
                companions += slot >= 26 * 26;
                auto alpha = static_cast<uint8_t *>(masks.ptr);
                constexpr unsigned n = shore::maskSide;
                unsigned sum = 0;
                for (unsigned j = 0; j < n; ++j) {
                    for (unsigned k = 0; k < n; ++k) {
                        unsigned ix = (slot % shore::maskColumns) * n + k,
                                 iy = (slot / shore::maskColumns) * n + j;
                        sum += alpha[ix + shore::maskColumns * n * iy];
                    }
                }
                require(sum > 0, "empty shadow");
                area += sum * (shore::maskSpan * shore::maskSpan / (255. * n * n));
            }
            auto p = a.root.xyz();
            double x = p.x + camera.eye.x - f.origin.x, y = p.y + camera.eye.y - f.origin.y;
            double zWorld = p.z + camera.eye.z + (p.x * p.x + p.y * p.y) / (2 * 6371000.);
            if (render.chart && i < rocks && (a.seed & 128u)) {
                auto &blocks = render.chart->blocks;
                auto it = std::find_if(blocks.begin(), blocks.end(),
                                       [&](const shore::Block &b) { return b.seed == a.seed; });
                require(it != blocks.end() && (a.t & 0xffffffu) == (it->tangent & 0xffffffu) &&
                            (a.n & 0xffffffu) == (it->normal & 0xffffffu),
                        "changed chart geometry");
                auto base = it->base() - (camera.eye - f.origin);
                base.z -= (base.x * base.x + base.y * base.y) / (2 * 6371000.);
                double reach = std::min(double(render.params[frame].limits.x), 165. * it->width);
                double t = std::clamp((length(base) / reach - .72) / .28, 0., 1.);
                double fade = 1. - t * t * (3. - 2. * t);
                auto delta = it->offset() * fade;
                require(length(p - (base + delta)) < .00015 &&
                            std::abs(a.root.w - it->diameter() * fade) < .00015,
                        "chart pivot or fade");
                double wet = ((a.cover >> 16) & 2047) / 128. - 8.;
                require((a.cover >> 27) == (it->shore >> 27) &&
                            std::abs(wet - it->wetHeight() - delta.z) <= .004,
                        "chart wet height");
                auto index = size_t(it - blocks.begin());
                require(!bankPieces.test(index), "duplicate chart block");
                bankPieces.set(index);
                continue;
            }
            if (useBuilding) {
                double eastGap = std::max(0., std::abs(x - centre) - 5.);
                double northGap = std::max(0., std::abs(y - centre) - 5.);
                require(std::hypot(eastGap, northGap) > .219 + .82 * a.root.w, "roof obstruction");
            }
            if (roads) {
                require(std::abs(y - centre) > 2.719 + .82 * a.root.w, "track obstruction");
            }
            require(std::isfinite(zWorld + x + y) && a.root.w >= 0. && a.root.w <= 6.4,
                    "geometry payload");
            worst = std::max(worst, std::abs(zWorld - surface(x, y)));
            int ix = int(x * 512.), iy = int(y * 512.);
            require(std::abs(x * 512. - (ix + .5)) < .015 && std::abs(y * 512. - (iy + .5)) < .015,
                    "page position");
            cells.emplace(std::pair{ix, iy}, a.seed);
        }
        if (render.chart) {
            require(bankPieces.count() == render.chart->blocks.size(), "incomplete chart");
        }
        if (bushes) {
            require(occupied.count() > 3, "too few projected crowns");
            auto mean = area / occupied.count();
            require(mean > .145 && mean < .45, "implausible normalized crown area");
            if (above < 6.) {
                printf("%u nearby companion silhouettes\n", companions);
                require(companions > 0, "empty secondary projection domain");
            }
            printf("%s %zu masks, sun %.1f degrees mean projected area %.4f\n", label,
                   occupied.count(), sunAngle, area / occupied.count());
        }
        require(worst < .00075, "anchor height");
        unsigned shaded = 0, contacts = 0;
        auto t = static_cast<const uint16_t *>(pixels.ptr);
        for (unsigned i = 0; i < dims.width * dims.height; ++i) {
            for (int j = 0; j < 4; ++j) {
                require((t[i * 4 + j] & 0x7c00) != 0x7c00, "nonfinite shading");
            }
            if (t[i * 4 + 3] != 0x4c40) {
                if (cloud) {
                    require(t[i * 4 + 3] < 0x3900, "cloud depth");
                }
                ++shaded;
            } else if (t[i * 4 + 1] < 0x3400) {
                ++contacts;
            }
        }
        printf("%s %u groups %u stones %u shrubs %u axial changes %u contacts |dz|max %.6fm\n",
               label, groups, rocks, plants, shaded, contacts, worst);
        if (flat) {
            require(shaded > 0 && contacts > 0, "empty rock or contact draw");
        }
        if (cloud) {
            require(shaded > 0 && contacts == 0, "cloud shadow leak");
        }
        if (!count) {
            require(!shaded && !contacts, "empty draw changed the frame");
        }
        return cells;
    }
};
} // namespace

int main(int argc, char **) try {
    Gpu gpu;
    gpu.open();
    Fixture x(gpu);
    constexpr F4 bare{.1f, 0, 0, .5f};
    x.terrain(1., 0.);
    auto bank = x.run("bare bank", 0, 1., bare, 0., 0., true);
    require(!bank.empty(), "no shoreline");
    auto fog = x.run("cloud", 1, 1., bare, 0., 0., false, false, false, 48., 17., true);
    require(fog.size() == bank.size(), "cloud changed the deposit");
    auto roads = x.run("bank track", 1, 1., bare, 0., 0., true, true);
    require(!roads.empty() && roads.size() < bank.size(), "track culling");
    unsigned polished = 0;
    for (auto &cell : bank) {
        polished += (cell.second & 63u) >= 48u;
    }
    require(polished > 20 && polished < bank.size(), "abrasion range");
    require(x.run("crown", 1, 1., {.52f, 0, 1, .5f}).empty(), "forest leak");
    require(x.run("snow", 0, 1., {.1f, 1, 0, .5f}).empty(), "snow leak");
    require(x.run("lake", 1, 1., bare, .85f).empty(), "lake leak");
    constexpr F4 herbs{.73f, 0., 0., .39f};
    x.terrain(3., 0.);
    x.run("shore birch", 0, 3., herbs, 0., 0., true, false, true);
    if (argc > 1) {
        for (int angle = 15; angle <= 90; angle += 15) {
            x.run("shore light", 1, 3., herbs, 0., 0., true, false, true, angle);
        }
    }
    x.run("track birch", 1, 3., herbs, 0., 0., true, true, true);
    x.run("near birch", 0, 3., herbs, 0., 0., true, false, true, 33., 4.8);
    x.terrain(200., 0.);
    require(x.run("level valley", 0, 200., bare).empty(), "valley leak");
    // A thick shoulder, a cap and a flake with signed XYZ offsets.
    // The hull bases coincide even when their shared LOD is changing.
    auto chart = std::make_shared<shore::Chart>();
    chart->row = {0, 0, 0, 0, 1};
    chart->banks = {{3u + (3u << 16), 0u, 3u, 196.f, 206.f}};
    constexpr unsigned bin = 480u * 512u, up = 127u << 16;
    constexpr unsigned salt = (17u << 27) | (971u << 16);
    chart->blocks = {{bin, bin, 200.f, 5.f, 127u, up, 255u, salt | 255u},
                     {bin, bin, 200.f, 5.f, 127u, up, 193u, salt | (36u << 8) | 255u},
                     {bin, bin, 200.f, 5.f, 127u | (218u << 24), up | (7u << 24), 205u,
                      salt | (247u << 8) | 94u}};
    x.render.chart = chart;
    x.run("chart", 0, 200., bare, 0., 0., true);
    x.run("chart shift", 1, 200., bare, 0., .713, true);
    x.run("chart LOD", 0, 200., bare, 0., .713, false, false, false, 48., 188.);
    auto &nodes = x.tiles.trees.front().nodes;
    std::fill(nodes.begin(), nodes.end(), Range{2048, 2048});
    x.run("chart alone", 1, 200., bare, 0., 0., true);
    std::fill(nodes.begin(), nodes.end(), Range{2049, 32000});
    x.render.chart.reset();
    require(!x.run("lake shore", 1, 200., bare, .21f, 0., true).empty(), "no elevated shoreline");
    require(x.run("meadow", 0, 200., herbs).empty(), "shrubs in open meadow");
    x.run("lake birch", 1, 200., herbs, .10f, 0., true, false, true);
    x.terrain(910., 0.);
    x.run("dwarf birch", 0, 910., herbs, 0., 0., true, false, true);
    if (argc > 1) {
        for (int angle = 15; angle <= 90; angle += 15) {
            x.run("dwarf light", 1, 910., herbs, 0., 0., true, false, true, angle);
        }
    }
    x.terrain(950., .68);
    auto talus = x.run("talus", 0, 950., bare);
    auto shifted = x.run("shifted", 1, 950., bare, 0., .713);
    unsigned stable = 0;
    for (auto &[p, q] : talus) {
        require((q & 63u) < 48u, "coastal abrasion on talus");
        auto it = shifted.find(p);
        if (it != shifted.end()) {
            require(it->second == q, "unstable shape");
            ++stable;
        }
    }
    printf("%u clasts matched across a fractional camera move\n", stable);
    require(stable >= 20 && stable > .75 * talus.size(), "insufficient stable anchors");
    Fixture occupied(gpu, true, true);
    occupied.terrain(1., 0.);
    auto yard = occupied.run("farm bank", 0, 1., bare, 0., 0., true);
    require(!yard.empty() && yard.size() < bank.size(), "roof culling");
    occupied.terrain(3., 0.);
    occupied.run("farm birch", 1, 3., herbs, 0., 0., true, false, true);
    Fixture fallback(gpu, false);
    fallback.terrain(3., 0.);
    fallback.run("no foliage atlas", 0, 3., herbs);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
