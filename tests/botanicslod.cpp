// Compare the absolute response across actual branch levels and the stand.
// Isolated crowns exclude ground, neighbour shadows and the atmosphere.
#include "branches.hpp"
#include "pass.hpp"
#include "space.hpp"
#include <array>
#include <charconv>
#include <cstdio>
#include <stdexcept>
#include <string_view>
using namespace fly;
using namespace fly::branches;

namespace {
// The lab shader uses the same fixed grid to select incident-light maps.
static_assert(variants == 4 && speciesCount == 3);

struct Reading {
    _Float16 x, y, z, w;
};

struct Lab {
    F4 right, up, v, sr, su, l;
};

struct Measurement {
    int count{};
    double direct{}, sky{}, stand{}, diffuse{};

    void add(F4 x) {
        if (!std::isfinite(x.x + x.y + x.z + x.w) || std::min({x.x, x.y, x.z, x.w}) < 0) {
            throw std::runtime_error("Invalid radiance");
        }
        ++count;
        direct += x.x;
        sky += x.y;
        stand += x.z;
        diffuse += x.w;
    }
};

struct Paired {
    int count{};
    double observed{}, predicted{}, full{}, clear{}, q{};

    void add(Reading p) {
        if (!p.w) {
            return;
        }
        ++count;
        observed += double(p.x) * double(p.z);
        predicted += double(p.y);
        full += double(p.z);
        clear += double(p.x);
        q += double(p.w) - 1;
    }
};

struct IntegratedSky {
    int count{}, firstCount{};
    double visible{}, integrated{}, projected{}, baseline{}, scalar{};

    void add(Reading p, bool first) {
        if (p.z == 0) {
            return;
        }
        ++count;
        visible += p.x;
        integrated += p.y;
        projected += p.z;
        if (first) {
            scalar += p.w;
            ++firstCount;
        } else {
            baseline += p.w;
        }
    }

    void print(double zenith, int species) const {
        if (!firstCount || firstCount >= count || !(visible > 0.) ||
            !std::isfinite(visible + integrated + projected + baseline + scalar)) {
            throw std::runtime_error("Missing or invalid sky sample");
        }
        // Hemisphere measure 2 pi divided by pi for each direct sample.
        std::printf("%.1f,%d,%g,%g,%g,%g,%g\n", zenith, species, 2 * visible / count,
                    2 * integrated / count, projected / count, baseline / (count - firstCount),
                    scalar / firstCount);
    }
};

struct Experiment {
    const Library &lib;
    uint32_t tile;
    VkExtent2D extent;
    Gpu gpu;
    Buffer model, readings;
    Image atlas, color, depth, shadow;
    Pass pass, source;
    VkDeviceSize first;

    explicit Experiment(const Library &data, uint32_t size, bool paired, bool sky)
        : lib(data), tile(size), extent{tile * variants, tile * speciesCount} {
        gpu.open();
        first = lib.vertices.size() * sizeof(Vertex);
        model.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                     lib.vertices.data(), first, lib.indices.data(), 2 * lib.indices.size());
        atlas.upload(gpu, {lib.width, lib.width}, VK_FORMAT_R8G8B8A8_UNORM, lib.atlas.data(),
                     lib.atlas.size(), lib.mips);
        color.create(gpu, extent, VK_FORMAT_R16G16B16A16_SFLOAT,
                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        if (paired) {
            shadow.create(gpu, extent, VK_FORMAT_R32G32B32A32_SFLOAT,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        }
        depth.create(gpu, extent, VK_FORMAT_D32_SFLOAT,
                     VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        readings.create(gpu, extent.width * extent.height * sizeof(Reading),
                        VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        Binding vertices = storage(model);
        vertices.buffer.range = first;
        if (paired) {
            pass.graphics(gpu, sky ? "botanicslod3.vert" : "botanicslod2.vert",
                          sky ? "botanicslod3.frag" : "botanicslod2.frag",
                          {color.format, depth.format, VK_CULL_MODE_NONE},
                          {vertices, texture(atlas, gpu.linear), texture(shadow, gpu.nearest)},
                          sizeof(Lab));
            source.graphics(gpu, "botanicslod1.vert", "botanicslod1.frag",
                            {shadow.format, depth.format, VK_CULL_MODE_NONE},
                            {vertices, texture(atlas, gpu.linear)}, sizeof(Lab));
        } else {
            pass.graphics(gpu, "botanicslod0.vert", "botanicslod0.frag",
                          {color.format, depth.format, VK_CULL_MODE_NONE},
                          {vertices, texture(atlas, gpu.linear)}, sizeof(Lab));
        }
    }

    const Reading *render(int level, const Lab &lab, bool light = false) {
        auto cmd = gpu.begin();
        auto &target = light ? shadow : color;
        auto &pipe = light ? source : pass;
        beginDrawing(cmd, &target, &depth, true);
        VkClearAttachment clear{VK_IMAGE_ASPECT_COLOR_BIT};
        VkClearRect full{{{}, extent}, 0, 1};
        vkCmdClearAttachments(cmd, 1, &clear, 1, &full);
        pipe.bind(cmd, 0, &lab);
        vkCmdBindIndexBuffer(cmd, model.handle, first, VK_INDEX_TYPE_UINT16);
        for (int s = 0; s < speciesCount; ++s) {
            for (int j = 0; j < variants; ++j) {
                auto d = lib.draw[s][j][level];
                VkViewport targetBox{
                    float(j * tile), float(s * tile), float(tile), float(tile), 0, 1};
                VkRect2D clip{{int(j * tile), int(s * tile)}, {tile, tile}};
                vkCmdSetViewport(cmd, 0, 1, &targetBox);
                vkCmdSetScissor(cmd, 0, 1, &clip);
                vkCmdDrawIndexed(cmd, d.indexCount, 1, d.firstIndex, int(d.firstVertex),
                                 s * variants + j);
            }
        }
        vkCmdEndRendering(cmd);
        if (light) {
            shadow.transition(cmd, sampled);
        } else {
            color.readback(cmd, readings);
        }
        gpu.finish(cmd);
        return static_cast<const Reading *>(readings.ptr);
    }

    void pairs(double sza, double orientationAngle) {
        Lab lab{};
        auto light = orientation(rad(orientationAngle), rad(90 - sza));
        lab.sr = pack(light.right, 4.6);
        lab.su = pack(light.up, 4.6 + 9 * std::sin(rad(sza)));
        lab.l = pack(light.forward);
        render(0, lab, true);
        auto evaluate = [&](double vza, double azimuth) {
            auto basis = orientation(rad(orientationAngle + azimuth), rad(90 - vza));
            lab.right = pack(basis.right, 4.6);
            lab.up = pack(basis.up, 4.6 + 9 * std::sin(rad(vza)));
            lab.v = pack(basis.forward);
            auto pixels = render(0, lab);
            for (int s = 0; s < speciesCount; ++s) {
                Paired a;
                for (uint32_t i = 0; i < tile * extent.width; ++i) {
                    a.add(*pixels++);
                }
                if (!a.count || !(a.full > 0.) ||
                    !std::isfinite(a.observed + a.predicted + a.full + a.q) ||
                    (vza == sza && azimuth == 0. && a.observed / a.full < .97)) {
                    throw std::runtime_error("Invalid joint visibility");
                }
                std::printf("%.1f,%.1f,%.1f,%.1f,%d,%g,%g,%g,%g,%g,%g\n", sza, vza, azimuth,
                            orientationAngle, s, length(basis.forward - light.forward),
                            a.observed / a.full, a.predicted / a.full, a.full / a.count,
                            a.clear / a.count, a.q / a.count);
            }
        };
        for (double raa : {0., 1., 3., 5., 10., 15., 20., 30., 45., 60., 90., 135., 180.}) {
            evaluate(sza, raa);
        }
        for (double zenith : {5., 25., 45., 65., 85.}) {
            evaluate(zenith, 0.);
            evaluate(zenith, 20.);
            evaluate(zenith, 90.);
            evaluate(zenith, 180.);
        }
    }

    void diffuse(bool compressed) {
        // Integrate an isotropic incident hemisphere. Reuse each light map for
        // all stationary cameras. Different grid sizes use a different yaw.
        constexpr int rays = 96;
        constexpr double zeniths[] = {0., 20., 45., 65., 84., 110.};
        constexpr int views = sizeof(zeniths) / sizeof(zeniths[0]);
        IntegratedSky totals[views][speciesCount]{};
        Lab lab{};
        double height = compressed ? 3.8 : 9.;
        for (int i = 0; i < rays; ++i) {
            auto elevation = std::asin((i + .5) / rays);
            auto light = orientation(i * pi * (3. - std::sqrt(5.)), elevation);
            lab.sr = pack(light.right, 4.6);
            lab.su = pack(light.up, 4.6 + height * std::cos(elevation));
            lab.l = pack(light.forward, compressed);
            render(0, lab, true);
            for (int j = 0; j < views; ++j) {
                auto basis = orientation(rad(tile < 200 ? 31. : 73.), rad(90 - zeniths[j]));
                lab.right = pack(basis.right, 4.6);
                lab.up = pack(basis.up, 4.6 + height * std::sin(rad(zeniths[j])));
                lab.v = pack(basis.forward, i == 0);
                auto pixels = render(0, lab);
                uint32_t perSpecies = tile * extent.width;
                for (uint32_t k = 0; k < speciesCount * perSpecies; ++k) {
                    totals[j][k / perSpecies].add(pixels[k], i == 0);
                }
            }
        }
        puts(compressed ? "vza,species,visible,integrated,projected,unscaled,scalar"
                        : "vza,species,visible,integrated,projected,baked,scalar");
        for (int j = 0; j < views; ++j) {
            for (int s = 0; s < speciesCount; ++s) {
                totals[j][s].print(zeniths[j], s);
            }
        }
    }

    void patchStatistics(double sza, double vza, double azimuth, double yaw, bool shortTree) {
        auto view = orientation(rad(yaw), rad(90 - vza));
        auto sun = orientation(rad(yaw + azimuth), rad(90 - sza));
        double height = shortTree ? 7.33 : 16.;
        double frameY = 4.6 + (shortTree ? 3.8 : 9.) * std::sin(rad(vza));
        Lab lab{pack(view.right, 4.6),       pack(view.up, frameY), pack(view.forward), {}, {},
                pack(sun.forward, shortTree)};
        auto pixels = render(0, lab);
        // Bin projected samples in the impostor's tangent disk. The last
        // bin contains protruding branches outside the idealized ellipse.
        constexpr int grid = 10;
        constexpr double radii[] = {2.35, 2.45, 2.8};
        constexpr double fraction[] = {.425, .302, .35};

        struct Patch {
            double x{}, y{}, beam{}, sky{};
            int count{};
        };

        for (int s = 0; s < speciesCount; ++s) {
            double radius = shortTree ? 2.03 : radii[s];
            double halfHeight = fraction[s] * height;
            double cy = (.5 * height - halfHeight) * view.up.z;
            double scale = std::hypot(halfHeight * view.up.z, radius * view.forward.z);
            Patch sample[grid * grid + 1]{};
            for (unsigned j = 0; j < tile; ++j) {
                double y = (frameY * (2 * (j + .5) / tile - 1) - cy) / scale;
                for (unsigned i = 0; i < extent.width; ++i) {
                    auto p = *pixels++;
                    if (p.w == 0) {
                        continue;
                    }
                    double x = 4.6 * (2 * ((i % tile) + .5) / tile - 1) / radius;
                    int id = x * x + y * y >= 1
                                 ? grid * grid
                                 : int((x + 1) * grid / 2) + grid * int((y + 1) * grid / 2);
                    auto &a = sample[id];
                    ++a.count;
                    a.x += x;
                    a.y += y;
                    a.beam += p.x;
                    a.sky += p.y;
                }
            }
            for (int j = 0; j <= grid * grid; ++j) {
                auto &a = sample[j];
                if (a.count < 4) {
                    continue;
                }
                std::printf("%.1f,%.1f,%.1f,%.1f,%d,%g,%g,%g,%g,%d,%d,%.8f,%.8f\n", sza, vza,
                            azimuth, yaw, s, radius, halfHeight, a.x / a.count, a.y / a.count, j,
                            a.count, a.beam / a.count, a.sky / a.count);
            }
        }
    }

    void shell(bool train, bool compressed) {
        puts("sza,vza,raa,yaw,species,radius,depth,x,y,bin,count,beam,sky");
        double yaw = train ? 11. : 79.;
        auto evaluate = [&](double vza) {
            for (double sza :
                 train ? std::array{10., 40., 67., 85.} : std::array{18., 31., 53., 75.}) {
                for (double raa : train ? std::array{0., 10., 40., 90., 135., 180.}
                                        : std::array{0., 5., 20., 60., 110., 170.}) {
                    patchStatistics(sza, vza, raa, yaw, compressed);
                }
            }
            if (vza < 90.) {
                for (double raa : train ? std::array{0., 1.5, 4., 10., 20., 45.}
                                        : std::array{0., 1., 3., 7., 16., 30.}) {
                    patchStatistics(vza, vza, raa, yaw, compressed);
                }
            }
        };
        if (train) {
            for (double vza : {0., 25., 48., 70., 89., 112.}) {
                evaluate(vza);
            }
        } else {
            for (double vza : {5., 18., 37., 59., 80., 95., 120.}) {
                evaluate(vza);
            }
        }
    }

    void compare(double sza, double vza, double azimuth) {
        Measurement samples[levels][speciesCount]{};
        for (int i = 0; i < 6; ++i) {
            auto basis = orientation(rad(i * 60 + azimuth), rad(90 - vza));
            auto sun = orientation(rad(i * 60), rad(90 - sza));
            Lab lab{pack(basis.right, 4.6),
                    pack(basis.up, 4.6 + 9 * std::sin(rad(vza))),
                    pack(basis.forward),
                    {},
                    {},
                    pack(sun.forward)};
            for (int k = 0; k < levels; ++k) {
                auto pixels = render(k, lab);
                uint32_t perSpecies = tile * extent.width;
                for (uint32_t j = 0; j < speciesCount * perSpecies; ++j) {
                    auto p = pixels[j];
                    if (p.w != 0) {
                        samples[k][j / perSpecies].add({p.x, p.y, p.z, p.w});
                    }
                }
            }
        }
        for (int s = 0; s < speciesCount; ++s) {
            auto &a = samples[0][s];
            if (!a.count) {
                throw std::runtime_error("Missing crown sample");
            }
            double sun = std::cos(rad(sza));
            std::printf("%5.1f %5.1f %5.1f %d   %.5f %.5f    %.5f %.5f", sza, vza, azimuth, s,
                        a.direct / (a.count * sun), a.sky / a.count, a.stand / (a.count * sun),
                        a.diffuse / a.count);
            for (int k = 1; k < levels; ++k) {
                auto &b = samples[k][s];
                if (!b.count) {
                    throw std::runtime_error("Missing LOD sample");
                }
                std::printf("    %.3f %.3f", b.direct * a.count / (a.direct * b.count),
                            b.sky * a.count / (a.sky * b.count));
            }
            puts("");
        }
    }
};
} // namespace

int main(int argc, char **argv) try {
    uint32_t tile = 128;
    std::string_view mode = argc > 1 ? argv[1] : "";
    bool sky = mode == "sky" || mode == "short";
    bool shell = mode == "shell" || mode == "shell-check" || mode == "shell-short";
    if (argc > 1) {
        if (argc != 3 || (mode != "pairs" && mode != "check" && !sky && !shell)) {
            throw std::runtime_error(
                "Usage: botanicslod [pairs|check|sky|short|shell|shell-check|shell-short "
                "resolution]");
        }
        std::string_view size = argv[2];
        auto result = std::from_chars(size.begin(), size.end(), tile);
        if (result.ec != std::errc{} || result.ptr != size.end() || tile < 64 || tile > 512) {
            throw std::runtime_error("Tile size outside [64,512]");
        }
    }
    auto library = build();
    Experiment lab(library, tile, argc > 1 && !shell, sky);
    if (shell) {
        lab.shell(mode == "shell", mode == "shell-short");
        return 0;
    }
    if (sky) {
        lab.diffuse(mode == "short");
        return 0;
    }
    if (argc > 1) {
        puts("sza,vza,raa,yaw,species,delta,observed,predicted,full,observedArea,predictedArea");
        if (mode == "pairs") {
            for (double sza : {20., 40., 60., 80.}) {
                lab.pairs(sza, 17.);
            }
        } else {
            for (double sza : {15., 33., 54., 74.}) {
                lab.pairs(sza, 83.);
            }
        }
        return 0;
    }
    puts(" SZA   VZA   RAA  sp   crown sun/sky      stand sun/sky     L1/L0 sun/sky    L2/L0 "
         "sun/sky");
    lab.compare(43., 0., 0.);
    lab.compare(36.6, 37.23, 19.79);
    lab.compare(36.6, 56.71, 23.43);
    lab.compare(43., 43., 0.);
    lab.compare(43., 65., 90.);
    lab.compare(43., 65., 180.);
    lab.compare(75., 75., 180.);
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
