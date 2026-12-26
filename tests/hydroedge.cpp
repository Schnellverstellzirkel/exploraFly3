// Isolated coverage lab. No render targets, assets or state are shared with the game.
#include "lakes.hpp"
#include "relief.hpp"
#include "views.hpp"
#include "hydroedge_lab.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>

using namespace fly;

namespace {
struct ViewData {
    Lens lens;
    GridFrame grid;
    F4 limits;
};

static_assert(sizeof(ViewData) == 112);

struct Label {
    float water;
    bool lake, sky;
};

struct Pixel {
    _Float16 water, lake, sky, check;
};

static_assert(sizeof(Pixel) == 8);

struct Mask {
    VkExtent2D size{};
    Image target;
    Buffer copy;
    Pass base, test;

    void create(const Gpu &gpu, const Image &depth, const Image &lake, const Image &crest,
                bool oracle = false, const Image *heights = nullptr) {
        size = depth.extent;
        if (oracle) {
            size.width /= 16;
            size.height /= 16;
        }
        target.create(gpu, size, VK_FORMAT_R16G16B16A16_SFLOAT,
                      VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        copy.create(gpu, sizeof(Pixel) * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                    true);
        auto inputs = {texture(depth, gpu.nearest), texture(lake, gpu.linear),
                       texture(crest, gpu.nearest), output(target),
                       texture(heights ? *heights : lake, gpu.linear)};
        base.compute(gpu, oracle ? "hydroedge_oracle.comp" : "hydroedge_base.comp", inputs,
                     sizeof(ViewData));
        if (!oracle) {
            test.compute(gpu, "hydroedge_test.comp", inputs, sizeof(ViewData));
        }
    }

    void dispatch(VkCommandBuffer cmd, const ViewData &view, bool filtered) {
        target.transition(cmd, storeOnly);
        (filtered ? test : base).bind(cmd, 0, &view);
        vkCmdDispatch(cmd, (size.width + 7) / 8, (size.height + 7) / 8, 1);
    }

    std::vector<Label> read(const Gpu &gpu, const ViewData &view, bool filtered) {
        auto cmd = gpu.begin();
        dispatch(cmd, view, filtered);
        target.readback(cmd, copy);
        gpu.finish(cmd);
        auto samples = static_cast<const Pixel *>(copy.ptr);
        std::vector<Label> result(size.width * size.height);
        for (size_t i = 0; i < result.size(); ++i) {
            auto p = samples[i];
            if (!(p.water >= 0 && p.water <= 1) || !(p.lake == 0 || p.lake == 1) ||
                !(p.sky == 0 || p.sky == 1) || p.check != 1) {
                throw std::runtime_error("Invalid coverage, sentinel or classification");
            }
            result[i] = {float(p.water), p.lake > 0, p.sky > 0};
        }
        return result;
    }
};

// Independent double-precision reference via clipping and polygon area.
double area(double f, double x, double y) {
    constexpr V3 corner[] = {{-.5, -.5}, {.5, -.5}, {.5, .5}, {-.5, .5}};
    V3 polygon[8];
    int n = 0;
    for (int j = 0; j < 4; ++j) {
        V3 a = corner[j], b = corner[(j + 1) & 3];
        double va = f + x * a.x + y * a.y, vb = f + x * b.x + y * b.y;
        if (va > 0) {
            polygon[n++] = a;
        }
        if ((va > 0) != (vb > 0)) {
            polygon[n++] = a + (b - a) * (va / (va - vb));
        }
    }
    double sum = 0.;
    for (int j = 0; j < n; ++j) {
        sum += cross(polygon[j], polygon[(j + 1) % n]).z;
    }
    return .5 * sum;
}

void probe(const Gpu &gpu) {
    constexpr unsigned count = 16381;
    Buffer data;
    data.create(gpu, count * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto values = static_cast<F4 *>(data.ptr);
    unsigned seed = 7;
    auto random = [&] {
        seed = 1664525u * seed + 1013904223u;
        return double(seed) / 4294967296.;
    };
    for (unsigned i = 0; i < count; ++i) {
        double s = std::exp2(90 * random() - 60);
        values[i] = {float(s * (random() - .5)), i % 17 ? float(s * (random() - .5)) : 0.f,
                     i % 19 ? float(s * (random() - .5)) : 0.f, -1};
        if (i % 23 == 0) {
            values[i].x = 0;
        }
        if (i % 29 == 0) {
            values[i].z = values[i].y * 1.e-7f;
        }
    }
    Pass pass;
    pass.compute(gpu, "hydroedge_probe.comp", {storage(data)});
    auto cmd = gpu.begin();
    pass.bind(cmd, 0);
    vkCmdDispatch(cmd, (count + 63) / 64, 1, 1);
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    b.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo sync{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    sync.memoryBarrierCount = 1;
    sync.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &sync);
    gpu.finish(cmd);
    double max = 0;
    for (unsigned i = 0; i < count; ++i) {
        auto p = values[i];
        if (!(p.w >= 0 && p.w <= 1)) {
            throw std::runtime_error("Invalid projected area");
        }
        max = std::max(max, std::abs(area(p.x, p.y, p.z) - p.w));
    }
    printf("Polygon reference · %u cases · max %.8g\n", count, max);
    if (max > 1.e-6) {
        throw std::runtime_error("Analytic half-plane coverage drift");
    }
}

double seaDepth(const Camera &camera, const Lens &lens, V3 ray) {
    constexpr double r = 6371000.;
    double radius = r + camera.eye.z;
    double b = -radius * ray.z, c = camera.eye.z * (2 * r + camera.eye.z);
    double d = c / (b + std::sqrt(b * b - c));
    return lens.forward.w / (d * dot(ray, lens.forward.xyz()));
}

void synthetic(const Gpu &gpu) {
    constexpr int width = 83, height = 75, side = 64;
    constexpr VkExtent2D size{width, height};
    constexpr double angles[]{0., .14, .8, 1.3, 1.571, 2.4, 3.13, 3.88, 4.712, 5.13, 5.67, 6.05};
    for (int mode = 0; mode < 6; mode++) {
        const bool waves = mode == 1, inland = mode == 2, sky = mode == 3, jump = mode == 4,
                   distant = mode == 5;
        const double altitude = waves ? 64. : inland ? 328. : 256.;
        const double heightToSurface = inland ? 256. : altitude;
        Camera camera{{0, 0, altitude},
                      orientation(0, sky ? pi * .5 : -pi * .5),
                      2. * std::atan(.5 * height / heightToSurface)};
        auto lens = camera.lens(double(width) / height);
        ViewData view{lens,
                      {{side / 2, side / 2, 1.f / side, 1.f / side}, {0, 0, float(altitude), 10}}};
        std::vector<uint8_t> water(side * side);
        if (inland) {
            for (int j = 0; j < side; j++) {
                for (int i = 0; i < side; i++) {
                    int level = 114 + 23 * (i - side / 2) - 17 * (j - side / 2);
                    water[j * side + i] = uint8_t(std::clamp(level, 0, 255));
                }
            }
        }
        Image lake;
        lake.upload(gpu, {side, side}, VK_FORMAT_R8_UNORM, water.data(), water.size());
        double max = 0., mse = 0., pointMse = 0.;
        int count = 0;
        int n = (sky || jump || inland) ? 1 : int(std::size(angles));
        for (int frame = 0; frame < n; ++frame) {
            const double a = std::cos(angles[frame]), b = std::sin(angles[frame]);
            const double offset = .371 + frame * .123;
            std::vector<float> z(width * height), w(width * height);
            std::vector<double> reference(width * height);
            for (int y = 0; y < height; y++) {
                for (int x = 0; x < width; x++) {
                    int i = y * width + x;
                    double u = x - width / 2, v = y - height / 2;
                    if (sky) {
                        continue;
                    }
                    if (inland) {
                        z[i] = float(lens.forward.w / heightToSurface);
                        reference[i] = area(114. - .448 * 255. + 2.3 * u + 1.7 * v, 2.3, 1.7);
                        continue;
                    }
                    V3 ray = lens.ray(2. * (x + .5) / width - 1., 2. * (y + .5) / height - 1.);
                    double flat = seaDepth(camera, lens, ray);
                    double crest = waves ? flat * (1.015 + .0001 * u - .0002 * v) : 0.;
                    double q = offset + u * a + v * b;
                    w[i] = float(crest);
                    if (jump) {
                        z[i] = q > 0 ? float(1.8 * flat) : 0.f;
                        reference[i] = q > 0 ? 0. : 1.;
                    } else {
                        double land = std::max(flat, crest) + .003 * q * flat;
                        z[i] = land > flat ? float(land) : distant ? float(.3 * flat) : 0.f;
                        reference[i] = area(-q, a, b);
                    }
                }
            }
            Image ground, crests;
            ground.upload(gpu, size, VK_FORMAT_R32_SFLOAT, z.data(), 4 * z.size());
            crests.upload(gpu, size, VK_FORMAT_R32_SFLOAT, w.data(), 4 * w.size());
            Mask mask;
            mask.create(gpu, ground, lake, crests);
            auto plain = mask.read(gpu, view, false);
            auto result = mask.read(gpu, view, true);
            if (frame == 0) {
                Mask oracle;
                oracle.create(gpu, ground, lake, crests, true);
                auto dense = oracle.read(gpu, view, false);
                for (int y = 0; y < height / 16; y++) {
                    for (int x = 0; x < width / 16; x++) {
                        int wet = 0, lakes = 0, skyPixels = 0;
                        for (int j = 0; j < 16; j++) {
                            for (int k = 0; k < 16; k++) {
                                auto t = plain[(y * 16 + j) * width + x * 16 + k];
                                wet += int(t.water);
                                lakes += t.lake;
                                skyPixels += t.sky;
                            }
                        }
                        auto ref = dense[y * (width / 16) + x];
                        if (ref.water != wet / 256.f || ref.lake != (lakes != 0) ||
                            ref.sky != (skyPixels != 0)) {
                            throw std::runtime_error(
                                "Dense reduction disagrees with native shader");
                        }
                    }
                }
            }
            for (int y = 2; y < height - 2; y++) {
                for (int x = 2; x < width - 2; x++) {
                    int i = y * width + x;
                    if (result[i].sky != sky || plain[i].sky != sky ||
                        result[i].lake != (inland && result[i].water > 0)) {
                        throw std::runtime_error("Wrong surface class");
                    }
                    double e = result[i].water - reference[i], p = plain[i].water - reference[i];
                    max = std::max(max, std::abs(e));
                    if ((reference[i] > 0 && reference[i] < 1) || e != 0 || p != 0) {
                        mse += e * e;
                        pointMse += p * p;
                        count++;
                    }
                }
            }
        }
        constexpr const char *names[]{"clipped", "wave", "lake", "sky", "occlusion", "far"};
        printf("%-10s · %4d mixed · RMS %.7f point %.7f max %.7f\n", names[mode], count,
               std::sqrt(mse / std::max(1, count)), std::sqrt(pointMse / std::max(1, count)), max);
        if (max > .001) {
            throw std::runtime_error("Synthetic contour drift");
        }
    }
}

struct Pose {
    const char *map;
    Camera camera;
    VkExtent2D extent;
    double density;
};

Pose pose(std::string_view name, bool bench) {
    if (name == "olden" || name == "vatn") {
        auto ref = reference(name);
        Camera camera = ref.scene.camera;
        if (bench) {
            return {ref.map, camera, {1920, 1080}, ref.scene.density};
        }
        // Preserve the registered pixel centres even though this is an off-axis crop.
        auto [x, y, w, h] = hydroedge::nativeCrop(name);
        camera.verticalFov =
            2. * std::atan(std::tan(.5 * camera.verticalFov) * h / ref.extent.height);
        camera.offsetX = (2. * x + w - ref.extent.width) / w;
        camera.offsetY = (2. * y + h - ref.extent.height) / h;
        return {ref.map, camera, {w, h}, ref.scene.density};
    }
    const auto size = bench ? VkExtent2D{1920, 1080} : VkExtent2D{320, 180};
    if (name == "bank") {
        return {"assets/fjord.efh",
                {{7200., 9690., 680.}, orientation(rad(-66), rad(-20), rad(29)), rad(53)},
                size,
                168};
    }
    if (name == "upper") {
        return {"assets/fjord.efh",
                {{-6976., -5373., 7600.}, orientation(rad(-12), rad(-74), rad(16)), rad(54)},
                size,
                168};
    }
    if (name == "outer") {
        return {"assets/fjord.efh",
                {{-11700., 9700., 10300.}, orientation(rad(43), rad(-77), rad(-34)), rad(55)},
                size,
                168};
    }
    if (name == "skye") {
        return {"assets/skye.efh",
                {{10960., -8920., 485.}, orientation(rad(335), rad(-16), rad(12)), rad(56)},
                size,
                168};
    }
    throw std::runtime_error("Expected olden | vatn | bank | upper | outer | skye");
}

struct RasterLab {
    Terrain field;
    Relief relief;
    Image lake;

    void create(const Gpu &gpu, const char *map) {
        field.load({&map, 1}, 1);
        relief.create(gpu, field);
        Lakes lakes;
        lakes.find(field);
        lake.upload(gpu, {uint32_t(field.width), uint32_t(field.height)}, VK_FORMAT_R8_UNORM,
                    lakes.water.data(), lakes.water.size());
    }

    ViewData draw(const Gpu &gpu, const Camera &camera, double density, Image &depth) {
        if (camera.eye.z < 128.) {
            throw std::runtime_error("This study disables the crest mesh");
        }
        auto cmd = gpu.begin();
        relief.draw(cmd, 0, field, depth, camera, density);
        depth.transition(cmd, sampled);
        gpu.finish(cmd);
        double aspect = double(depth.extent.width) / depth.extent.height;
        return {camera.lens(aspect),
                relativeGrid(field, camera.eye),
                {float(density), float(relief.tiles.clearance2(field, camera.eye))}};
    }
};

struct RasterTarget {
    Image depth;
    Mask mask;

    void create(const Gpu &gpu, const RasterLab &lab, VkExtent2D size, bool dense = false) {
        if (dense) {
            size.width *= 16;
            size.height *= 16;
        }
        depth.create(gpu, size, VK_FORMAT_D32_SFLOAT,
                     VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        // No camera in this set approaches the crest-mesh altitude. Supply a
        // valid full-size descriptor at the unused wave slot nonetheless.
        mask.create(gpu, depth, lab.lake, depth, dense, &lab.relief.heights);
    }
};

struct Error {
    double sum = 0., squared = 0., absolute = 0., peak = 0.;
    size_t count = 0;

    void add(double d) {
        sum += d;
        squared += d * d;
        absolute += std::abs(d);
        peak = std::max(peak, std::abs(d));
        ++count;
    }

    double rms() const { return std::sqrt(squared / std::max<size_t>(1, count)); }
};

struct Method {
    Error edge, all, motion, allMotion;
    size_t leaks = 0, dual = 0;

    void report(const char *name) const {
        printf("%s · partial RMS %.6f MAE %.6f bias %+.6f · all RMS %.7f max %.6f · delta RMS %.6f "
               "all %.7f · outside %zu · mixed %zu\n",
               name, edge.rms(), edge.absolute / std::max<size_t>(1, edge.count),
               edge.sum / std::max<size_t>(1, edge.count), all.rms(), all.peak, motion.rms(),
               allMotion.rms(), leaks, dual);
    }
};

struct Sample {
    std::array<double, 3> value{};
    double reference = 0.;
    bool valid = false;
};

void compare(const Gpu &gpu, RasterLab &lab, const Pose &v, int frames, bool flight = false) {
    RasterTarget native, dense;
    native.create(gpu, lab, v.extent);
    dense.create(gpu, lab, v.extent, true);
    size_t n = size_t(v.extent.width) * v.extent.height;
    std::vector<Sample> previous(n), current(n);
    std::array<Method, 3> measures{};
    int inland = 0, sea = 0;
    // Standard Vulkan four-sample positions, with material classification
    // evaluated independently at each position. This is stronger than
    // retaining a single material lookup under hardware multisampling.
    constexpr double offsets[4][2] = {{.375, .125}, {.875, .375}, {.125, .625}, {.625, .875}};
    for (int k = 0; k < frames; k++) {
        Camera camera = v.camera;
        if (flight) {
            // 96 m/s and 1.2 degrees/s at 60 Hz. Rebuild the patch selection
            // for the new camera, including the actual moving morph bands.
            V3 f = camera.axes.forward;
            camera.eye += unit({f.x, f.y, 0.}) * (1.6 * k);
            Axes yaw = orientation(rad(.02 * k));
            camera.axes = {yaw.world(camera.axes.right), yaw.world(f), yaw.world(camera.axes.up)};
        } else {
            camera.offsetX += 2. * .173 * k / v.extent.width;
            camera.offsetY += 2. * .109 * k / v.extent.height;
        }
        auto params = lab.draw(gpu, camera, v.density, native.depth);
        auto hard = native.mask.read(gpu, params, false);
        auto coverage = native.mask.read(gpu, params, true);
        auto fine = lab.draw(gpu, camera, v.density, dense.depth);
        auto oracle = dense.mask.read(gpu, fine, false);
        for (size_t i = 0; i < n; i++) {
            current[i] = {{hard[i].water, 0., coverage[i].water},
                          oracle[i].water,
                          !oracle[i].sky && !hard[i].sky};
        }
        for (const auto &pair : offsets) {
            Camera c = camera;
            c.offsetX += 2. * (pair[0] - .5) / v.extent.width;
            c.offsetY += 2. * (pair[1] - .5) / v.extent.height;
            auto p = lab.draw(gpu, c, v.density, native.depth);
            auto taps = native.mask.read(gpu, p, false);
            for (size_t i = 0; i < n; i++) {
                current[i].value[1] += .25 * taps[i].water;
                if (taps[i].sky) {
                    current[i].valid = false;
                }
            }
        }
        for (size_t i = 0; i < n; i++) {
            const Sample &s = current[i], &old = previous[i];
            if (!s.valid) {
                continue;
            }
            bool partial = s.reference > 0 && s.reference < 1;
            if (partial) {
                (oracle[i].lake ? inland : sea)++;
            }
            for (int method = 0; method < 3; method++) {
                Method &stats = measures[method];
                double value = s.value[method], e = value - s.reference;
                stats.all.add(e);
                if (partial) {
                    stats.edge.add(e);
                } else if (std::abs(e) > 1. / 64.) {
                    ++stats.leaks;
                }
                if (old.valid) {
                    double change = e - (old.value[method] - old.reference);
                    stats.allMotion.add(change);
                    if (partial || s.reference != old.reference) {
                        stats.motion.add(change);
                    }
                }
                if (value > 0. && value < 1.) {
                    ++stats.dual;
                }
            }
        }
        previous.swap(current);
    }
    printf("%u×%u × %d · 256 spp · %d inland + %d sea mixed / %zu visible · %zu moving\n",
           v.extent.width, v.extent.height, frames, inland, sea, measures[0].all.count,
           measures[0].motion.count);
    measures[0].report("Point");
    measures[1].report("4x   ");
    measures[2].report("Area ");
    if (inland + sea > 100 && measures[2].all.rms() >= measures[0].all.rms()) {
        throw std::runtime_error("Coverage regressed against centre sampling");
    }
}

void timing(const Gpu &gpu, RasterLab &lab, const Pose &v) {
    RasterTarget target;
    target.create(gpu, lab, v.extent);
    auto p = lab.draw(gpu, v.camera, v.density, target.depth);
    auto mask = target.mask.read(gpu, p, true);
    size_t dual =
        std::count_if(mask.begin(), mask.end(), [](Label l) { return l.water > 0 && l.water < 1; });
    printf("%u×%u mask · %zu mixed of %zu\n", v.extent.width, v.extent.height, dual, mask.size());
    hydroedge::times(
        gpu, [&](VkCommandBuffer cmd, bool filtered) { target.mask.dispatch(cmd, p, filtered); });
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2) {
        throw std::runtime_error("Expected smoke or compare | pan | flight | bench and view");
    }
    std::string_view mode = argv[1];
    Gpu gpu;
    gpu.open();
    if (mode == "smoke") {
        probe(gpu);
        synthetic(gpu);
        Pose tiny = pose("outer", false);
        tiny.extent = {31, 19};
        tiny.density = 96;
        RasterLab lab;
        lab.create(gpu, tiny.map);
        compare(gpu, lab, tiny, 1);
    } else {
        if (argc != 3) {
            throw std::runtime_error("Expected a second argument naming a view");
        }
        Pose v = pose(argv[2], mode == "bench");
        RasterLab lab;
        lab.create(gpu, v.map);
        printf("%s · %s · derived terrain, see assets/SOURCES.md\n", argv[1], argv[2]);
        if (mode == "compare" || mode == "pan") {
            compare(gpu, lab, v, mode == "pan" ? 8 : 1);
        } else if (mode == "flight") {
            compare(gpu, lab, v, 8, true);
        } else if (mode == "bench") {
            timing(gpu, lab, v);
        } else {
            throw std::runtime_error("Unknown study mode");
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
