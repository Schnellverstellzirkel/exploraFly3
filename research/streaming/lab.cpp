#include "atlas.hpp"
#include "truth.hpp"
#include "frames.hpp"
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>
using namespace streaming;
using truth::Disc;
using truth::Field;

namespace {
void require(bool valid, const char *message) {
    if (!valid) {
        throw std::runtime_error(message);
    }
}

struct Angle {
    double yaw, elevation;

    V3 sun() const { return orientation(rad(yaw), rad(elevation)).forward; }
};

constexpr Angle directions[]{{1., 1.},    {25., 7.},   {45., 13.},   {67., 7.},  {90., 25.},
                             {135., 13.}, {175., 19.}, {-110., 24.}, {263., 70.}};
constexpr Angle stress[]{{1., 1.},     {45., 13.},  {90., 3.},   {180., 27.}, {225., 89.},
                         {-110., 24.}, {263., 70.}, {-37., .04}, {55., 90.}};

struct Error {
    double mae{}, sum2{}, peak{};
    int count{}, large{};

    void add(double d) {
        require(std::isfinite(d), "Non-finite measurement");
        d = std::abs(d);
        mae += d;
        sum2 += d * d;
        peak = std::max(peak, d);
        count++;
        large += d > .05;
    }

    double rms() const { return std::sqrt(sum2 / std::max(1, count)); }

    void show(const char *name) const {
        printf(" %10s %8d MAE %9.6f RMS %9.6f max %9.6f >5%% %8.4f%%\n", name, count,
               mae / std::max(count, 1), rms(), peak, 100. * large / std::max(count, 1));
    }
};

struct Params {
    GridFrame grid;
    F4 axis;
    F4 mapping, sun;
};

Params params(VkExtent2D d, const Sweep &s) {
    return {{{0, 0, 1.f / d.width, 1.f / d.height}, {0, 0, 600, 10}}, s.axis, {}};
}

void upload(const Gpu &gpu, const Field &field, Image &heights) {
    heights.upload(gpu, field.dims, VK_FORMAT_R16_UNORM, field.heights.data(),
                   2 * field.heights.size());
}

Field scene(const char *path) {
    Field f{{gridSide, gridSide}, loadHeights(path)};
    f.measure();
    return f;
}

Field sample(int width, int height) {
    Field f{{unsigned(width), unsigned(height)}, Heights(size_t(width) * height)};
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            double h = 150. + 130. * std::sin(x * .06) + 85. * std::sin(y * .04) +
                       60. * std::cos((x - y) * .027);
            f.heights[y * width + x] = uint16_t(std::lround((128. + h) * 16.));
        }
    }
    f.measure();
    return f;
}

double fraction(double d, double r) {
    double t = std::clamp(.5 + .5 * d / r, 0., 1.);
    return t * t * (3. - 2. * t);
}

struct Encoded {
    double distance, mid, radius;
};

Encoded decode(const Buffer &buf, int k, int format) {
    if (format < 1) {
        auto p = static_cast<const uint16_t *>(buf.ptr) + 4 * k;
        auto get = [&](int i) { return double(std::bit_cast<_Float16>(p[i])); };
        return {1. - .5 * (get(2) + get(3)), .5 * (get(0) + get(1)), 1.6 + .5 * (get(1) - get(0))};
    }
    if (format == 1) {
        auto p = static_cast<const uint8_t *>(buf.ptr) + 4 * k;
        double r = 1.6 * std::exp2(p[2] * (11. / 255.));
        return {(p[3] * (8. / 255.) - 4.) * r, (p[0] * 256 + p[1]) / 16. - 128., r};
    }
    auto q = static_cast<const uint32_t *>(buf.ptr)[k];
    require(std::isnormal(std::bit_cast<float>(q)), "Unwritten or abnormal payload");
    uint32_t d = ((q >> 22) & 511u) - 2u;
    double distance = std::bit_cast<float>((124u << 23) + (d << 18)) - .125;
    uint32_t r = (q >> 15) & 127u;
    constexpr uint32_t stepCode = (11u * (1u << 23u) + 63u) / 127u;
    double radius = format == 3 ? std::bit_cast<float>(std::bit_cast<uint32_t>(1.6f) + r * stepCode)
                                : 1.6 * std::exp2(r * (11. / 127.));
    if (format >= 4) {
        constexpr uint32_t physicalStep = (15u * (1u << 23u) + 63u) / 127u;
        radius = std::bit_cast<float>(std::bit_cast<uint32_t>(.125f) + r * physicalStep);
    }
    uint32_t c = q & 32767u;
    return {q >> 31 ? -distance : distance,
            c == 0 ? -4096. : std::min(c * .125 - 128., c * 4. - 2112.), radius};
}

// Compare every written texel against a serial double-precision recurrence.
struct Check {
    Error centre, land, air;

    void read(const Field &f, const Buffer &buf, int format, Sweep s) {
        auto ax = s.axis;
        int w = int(f.dims.width), h = int(f.dims.height);
        int m = ax.x ? h : w, n = ax.x ? w : h;
        int visited = 0;
        for (int ray = 0; ray < s.lineCount(f.dims); ray++) {
            int row = ray - int(s.slopes.z);
            double u = -4096, l = -4096;
            for (int i = 0; i < m; i++) {
                int cell = row + int(std::floor(ax.z * i + .5f));
                if (cell < 0 || cell >= n) {
                    continue;
                }
                int a = int(ax.w) + i * int(ax.y);
                double b = double(row) + double(ax.z) * i;
                auto get = [&](int j) {
                    j = std::clamp(j, 0, n - 1);
                    return altitude(f.heights[ax.x ? a * w + j : j * w + a]);
                };
                int b0 = int(std::floor(b));
                double terrain = std::lerp(get(b0), get(b0 + 1), b - b0);
                double z = std::max(0., terrain);
                int y = (row % n + n) % n;
                auto result = decode(buf, ax.x ? a * w + y : y * w + a, format);
                require(std::isfinite(result.mid + result.radius + result.distance) &&
                            result.radius > 0,
                        "Invalid envelope");
                double mid = .5 * (u + l), r = 1.6 + .5 * (l - u);
                if (format >= 4) {
                    // Evaluate the same smooth reference function in every
                    // format. The physical receiver model is tested separately.
                    result.radius += 1.6;
                    result.distance += 1.;
                    r = std::max(r, 1.725);
                }
                if (mid >= -64) {
                    centre.add(result.mid - mid);
                }
                land.add(fraction(result.distance, result.radius) - fraction(z + 1. - mid, r));
                if (mid >= z) {
                    air.add(fraction(mid - result.mid, result.radius) - .5);
                }
                double blocker = format >= 5 ? terrain : z;
                u = std::max(-4096., std::max(blocker, u) - s.slopes.x);
                l = std::max(-4096., std::max(blocker, l) - s.slopes.y);
                visited++;
            }
        }
        require(visited == w * h, "Incomplete CPU coverage");
    }
};

void readOnHost(VkCommandBuffer cmd, VkPipelineStageFlags2 stage, VkAccessFlags2 access) {
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = stage;
    b.srcAccessMask = access;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
}

void copyAtlas(VkCommandBuffer cmd, Image &img, Buffer &copy) {
    if (img.format != VK_FORMAT_R32_SFLOAT) {
        img.readback(cmd, copy);
        return;
    }
    require(copy.size >= 4ull * img.extent.width * img.extent.height,
            "Insufficient readback storage");
    img.transition(cmd, copyFrom);
    VkBufferImageCopy area{};
    area.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    area.imageExtent = {img.extent.width, img.extent.height, 1};
    vkCmdCopyImageToBuffer(cmd, img.handle, copyFrom.layout, copy.handle, 1, &area);
    readOnHost(cmd, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
}

void verify(const Gpu &gpu, int width, int height, std::span<const Angle> sun,
            std::span<const Mode> variants = modes) {
    auto f = sample(width, height);
    Image heights;
    upload(gpu, f, heights);
    Buffer copy;
    copy.create(gpu, 8 * f.heights.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    for (auto mode : variants) {
        if ((mode.wave && !waves(gpu)) || !supports(gpu, mode.pixels())) {
            continue;
        }
        Atlas atlas;
        atlas.create(gpu, heights, mode, true);
        Check check;
        for (auto angle : sun) {
            auto s = Sweep::forSun(f.dims, angle.sun());
            auto cmd = gpu.begin();
            atlas.field.transition(cmd, copyTo);
            VkClearColorValue invalid{};
            for (auto &v : invalid.float32) {
                v = mode.format == 1 ? 0.f : std::numeric_limits<float>::quiet_NaN();
            }
            vkCmdClearColorImage(cmd, atlas.field.handle, copyTo.layout, &invalid, 1,
                                 &atlas.field.range);
            atlas.dispatch(cmd, s);
            copyAtlas(cmd, atlas.field, copy);
            gpu.finish(cmd);
            check.read(f, copy, mode.format, s);
        }
        printf("%dx%d %-9s · %d texels · midpoint max %.5f m · ground RMS %.6f peak %.5f · air RMS "
               "%.6f peak %.5f\n",
               width, height, mode.name, check.land.count, check.centre.peak, check.land.rms(),
               check.land.peak, check.air.rms(), check.air.peak);
        // Half storage can truncate a complete 0.25 m step in [256,512).
        // The visibility derivative is bounded by 0.75/1.6 per metre.
        double centreLimit = mode.format <= 0 ? .36 : .16;
        require(check.centre.peak < centreLimit && check.air.peak < .75 * centreLimit / 1.6 &&
                    check.land.rms() < .012,
                "Excess texel error");
    }
}

void requirements(const Gpu &gpu) {
    for (auto mode : {stock, normal, fast}) {
        if (!supports(gpu, mode.pixels())) {
            continue;
        }
        for (auto dims : {VkExtent2D{4096, 4096}, VkExtent2D{12288, 8192}}) {
            if (std::max(dims.width, dims.height) > gpu.properties.limits.maxImageDimension2D) {
                continue;
            }
            // Deliberately never allocate or bind memory for this query.
            VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            ci.imageType = VK_IMAGE_TYPE_2D;
            ci.format = mode.pixels();
            ci.extent = {dims.width, dims.height, 1};
            ci.mipLevels = ci.arrayLayers = 1;
            ci.samples = VK_SAMPLE_COUNT_1_BIT;
            ci.usage = use;
            VkImage image{};
            VK_TRY(vkCreateImage(gpu.device, &ci, nullptr, &image));
            VkMemoryRequirements req;
            vkGetImageMemoryRequirements(gpu.device, image, &req);
            vkDestroyImage(gpu.device, image, nullptr);
            printf("%s %ux%u requires %.3f MiB alignment %llu\n", mode.name, dims.width,
                   dims.height, double(req.size) / (1024 * 1024),
                   (unsigned long long)req.alignment);
        }
    }
}

struct Rand {
    uint32_t state{0x473812b1u};

    double uniform() {
        state = 1664525u * state + 1013904223u;
        return (double(state) + .5) * 0x1p-32;
    }
};

constexpr int probes = 16384, offshore = 4096, inside = probes - offshore;
#ifdef RECEIVER_CELLS
constexpr Mode consumers[]{stock,
                           proposed,
                           {"rows", 8, false, "proposed.comp"},
                           {"slice", 9, false, "proposed.comp"},
                           {"sign", 10, false, "proposed.comp"}};
#else
constexpr Mode consumers[]{stock, subgroup, normal, compact, fast, k1, proposed, tilt};
#endif
using Data = std::vector<F4>;

Data points(const Field &f) {
    Rand r;
    Data query(probes);
    for (auto &p : query) {
        p.x = float(1. + r.uniform() * (f.dims.width - 3));
        p.y = float(1. + r.uniform() * (f.dims.height - 3));
        double h = f.at(p.x, p.y);
        p.w = float(h);
        p.z = float(h + (h == 0 ? 0 : std::exp2(9 * r.uniform())));
    }
    for (int k = 0; k < offshore; k++) {
        auto &p = query[k + inside];
        float d = float(1. + std::exp2(11. * r.uniform()));
        if (k % 4 == 0) {
            p.x = -d;
        }
        if (k % 4 == 1) {
            p.x = f.dims.width - 1 + d;
        }
        if (k % 4 == 2) {
            p.y = -d;
        }
        if (k % 4 == 3) {
            p.y = f.dims.height - 1 + d;
        }
        p.w = 0;
        p.z = k % 8 < 4 ? 0.f : float(std::exp2(10. * r.uniform()));
    }
    return query;
}

using Records = std::array<Data, std::size(consumers)>;
using Trials = std::array<Records, std::size(directions)>;

Trials capture(const Gpu &gpu, const Field &f) {
    Image heights;
    upload(gpu, f, heights);
    Buffer positions, observations;
    auto inputs = points(f);
    positions.create(gpu, sizeof(F4) * probes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    observations.create(gpu, sizeof(F4) * probes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    memcpy(positions.ptr, inputs.data(), positions.size);
    Trials trials;
    for (size_t j = 0; j < std::size(consumers); j++) {
        auto mode = consumers[j];
        if (mode.wave && !waves(gpu)) {
            mode.wave = false;
            mode.overrideFile = nullptr;
        }
        Atlas atlas;
        atlas.create(gpu, heights, mode);
        Pass query;
        query.compute(gpu, mode.consumer("probe").c_str(),
                      {texture(atlas.field, gpu.repeat), storage(positions), storage(observations)},
                      sizeof(Params));
        for (size_t i = 0; i < std::size(directions); i++) {
            auto s = Sweep::forSun(f.dims, directions[i].sun());
            auto cfg = params(f.dims, s);
            cfg.sun = pack(directions[i].sun());
            auto cmd = gpu.begin();
            atlas.dispatch(cmd, s);
            query.bind(cmd, 0, &cfg);
            vkCmdDispatch(cmd, 16, 16, 1);
            readOnHost(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                       VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
            gpu.finish(cmd);
            auto ptr = static_cast<const F4 *>(observations.ptr);
            auto &results = trials[i][j];
            results.assign(ptr, ptr + probes);
            for (auto q : results) {
                require(std::isfinite(q.x + q.y + q.z + q.w) && q.x >= 0 && q.x <= 1 && q.y >= 0 &&
                            q.y <= 1 && q.w > 0,
                        "Invalid probe");
            }
        }
    }
    return trials;
}

void compare(const Trials &t) {
    for (size_t j = 1; j < std::size(consumers); j++) {
        printf("%s vs RGBA16F baseline\n", consumers[j].name);
        Error ground, air;
        for (auto &trial : t) {
            for (int k = 0; k < inside; k++) {
                auto ref = trial[0][k], candidate = trial[j][k];
                ground.add(candidate.x - ref.x);
                air.add(candidate.y - ref.y);
            }
        }
        ground.show("ground");
        air.show("air");
        if (consumers[j].format != 1 && consumers[j].format < 4) {
            require(ground.rms() < .008 && air.rms() < .015, "Excess interpolation error");
        }
    }
}

// Refuse recordings made for a different version of the height field.
// The terrain tools can regenerate an island while the lab is running.
using Header = std::array<uint32_t, 7>;

Header signature(const Field &f) {
    uint32_t checksum = 0;
    for (auto h : f.heights) {
        checksum = (checksum * 16777619u) ^ h;
    }
    return {4,      f.dims.width,         f.dims.height,        checksum,
            probes, std::size(consumers), std::size(directions)};
}

void save(const Field &f, const Trials &t, const char *path) {
    std::ofstream out(path, std::ios::binary);
    auto info = signature(f);
    out.write(reinterpret_cast<const char *>(info.data()), sizeof info);
    for (auto &trial : t) {
        for (auto &records : trial) {
            out.write(reinterpret_cast<const char *>(records.data()), probes * sizeof(F4));
        }
    }
    require(bool(out), "Unable to write measurements");
}

Trials read(const Field &f, const char *path) {
    Trials t;
    std::ifstream in(path, std::ios::binary);
    Header info{};
    in.read(reinterpret_cast<char *>(info.data()), sizeof info);
    require(in && info == signature(f), "Missing or incompatible terrain recording");
    for (auto &trial : t) {
        for (auto &records : trial) {
            records.resize(probes);
            in.read(reinterpret_cast<char *>(records.data()), probes * sizeof(F4));
        }
    }
    require(bool(in), "Missing or truncated probe recording");
    return t;
}

void physical(Field f, const Trials &t, int n, bool linear) {
    auto p = points(f);
    f.bilinear = linear;

    struct Measures {
        Error land, incident, air, water, beyond;
    } results[std::size(consumers)];

    Error quadrature;
    for (size_t i = 0; i < std::size(directions); i++) {
        auto angle = directions[i];
        Disc disc(rad(angle.yaw), rad(angle.elevation), 13);
        Disc refined(rad(angle.yaw), rad(angle.elevation), 39);
        for (int k = 0; k < n; k++) {
            auto a = p[k];
            V3 normalAt{};
            double h = f.at(a.x, a.y, &normalAt);
            V3 surface{a.x, a.y, h};
            double g = disc.visible(f, surface), v = h == 0 ? g : disc.visible(f, a.xyz());
            if (k % 11 == 0) {
                quadrature.add(g - refined.visible(f, surface));
            }
            double cosine = std::max(0., dot(normalAt, angle.sun()));
            for (size_t j = 0; j < std::size(consumers); j++) {
                auto q = t[i][j][k];
                if (h > 0) {
                    results[j].land.add(q.x - g);
                    results[j].incident.add(cosine * (q.x - g));
                    if (a.z >= h) {
                        results[j].air.add(q.y - v);
                    }
                } else if (a.z == 0.) {
                    results[j].water.add(q.y - v);
                }
            }
        }
        for (int k = inside; k < inside + std::min(n, offshore); k++) {
            auto a = p[k];
            double v = disc.visible(f, a.xyz());
            for (size_t j = 0; j < std::size(consumers); j++) {
                results[j].beyond.add(t[i][j][k].y - v);
            }
        }
    }
    quadrature.show("13vs39");
    for (size_t j = 0; j < std::size(consumers); j++) {
        printf("%s vs angular reference\n", consumers[j].name);
        auto &r = results[j];
        r.land.show("land");
        r.incident.show("incident");
        r.air.show("air");
        r.water.show("water");
        r.beyond.show("offshore");
    }
}

void cost(const Gpu &gpu, const Field &f, int n, bool smoke = false,
          std::span<const Mode> variants = modes) {
    Image heights, target;
    upload(gpu, f, heights);
    VkExtent2D size = smoke ? VkExtent2D{128, 64} : VkExtent2D{1920, 1080};
    target.create(gpu, size, VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT);
    Frame frame;
    frame.create(gpu, 0);
    require(frame.queries != VK_NULL_HANDLE, "GPU timestamps unavailable");
    for (auto mode : variants) {
        if ((mode.wave && !waves(gpu)) || !supports(gpu, mode.pixels())) {
            continue;
        }
        auto begin = std::chrono::steady_clock::now();
        Atlas atlas;
        atlas.create(gpu, heights, mode);
        double createMs =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin)
                .count();
        Pass land, air;
        auto inputs = {texture(atlas.field, gpu.repeat), output(target)};
        land.compute(gpu, mode.consumer("costLand").c_str(), inputs, sizeof(Params));
        air.compute(gpu, mode.consumer("costAir").c_str(), inputs, sizeof(Params));
        printf("%s resource+pipeline wall %.4f ms\n", mode.name, createMs);
        std::array<std::vector<double>, 6> timings;
        for (auto &samples : timings) {
            samples.reserve(n);
        }
        for (int i = smoke ? 0 : -8; i < n; i++) {
            // Vary the solar direction so every requested allocation is rebuilt.
            auto angle = directions[(i + 9) % std::size(directions)];
            auto s = Sweep::forSun(f.dims, angle.sun());
            auto cfg = params(f.dims, s);
            cfg.sun = pack(angle.sun());
            auto cmd = frame.begin();
            auto start = std::chrono::steady_clock::now();
            atlas.dispatch(cmd, s);
            double record =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                    .count();
            frame.mark("build");
            auto receiver = [&](Pass &pass, const char *name, float scale) {
                cfg.mapping = {scale, scale, .5f * (f.dims.width - scale * size.width),
                               .5f * (f.dims.height - scale * size.height)};
                if (scale < 0.) {
                    cfg.mapping = {.75f, .75f, -.5f * size.width,
                                   .5f * (f.dims.height - .75f * size.height)};
                }
                target.transition(cmd, storeOnly);
                pass.bind(cmd, 0, &cfg);
                vkCmdDispatch(cmd, size.width / 8, size.height / 8, 1);
                frame.mark(name);
            };
            receiver(land, "near", .125);
            receiver(land, "far", 1.5);
            receiver(air, "air", .5);
            receiver(air, "coast", -1.);
            frame.submit();
            frame.wait();
            if (i < 0) {
                continue;
            }
            for (size_t k = 0; k + 1 < timings.size(); k++) {
                timings[k].push_back(frame.report.ms[k]);
            }
            timings.back().push_back(record);
        }
        for (size_t k = 0; k < timings.size(); k++) {
            auto &values = timings[k];
            std::sort(values.begin(), values.end());
            auto percentile = [&](double p) { return values[int((n - 1) * p)]; };
            printf("  %-6s p50 %.6f p95 %.6f p99 %.6f max %.6f ms\n",
                   k + 1 < timings.size() ? frame.report.names[k] : "CPU", percentile(.5),
                   percentile(.95), percentile(.99), values.back());
        }
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc == 5 && (!strcmp(argv[1], "physical") || !strcmp(argv[1], "bilinear"))) {
        int n = atoi(argv[4]);
        require(n >= 1 && n <= inside, "Invalid sample count");
        auto f = scene(argv[2]);
        auto t = read(f, argv[3]);
        physical(std::move(f), t, n, !strcmp(argv[1], "bilinear"));
        return 0;
    }
    Gpu gpu;
    gpu.open();
    printf("Subgroup scan %s\n", waves(gpu) ? "available" : "unavailable");
    if (argc == 2 && !strcmp(argv[1], "verify")) {
        verify(gpu, 273, 139, stress);
        verify(gpu, 23, 4096, std::array<Angle, 1>{{{63.429, .8}}});
        auto f = sample(273, 139);
        auto t = capture(gpu, f);
        compare(t);
    } else if (argc == 2 && !strcmp(argv[1], "long")) {
        constexpr Mode selected[]{proposed};
        verify(gpu, 12288, 47, std::array<Angle, 2>{{{89.1, 2.4}, {-89.3, 17.}}}, selected);
        verify(gpu, 39, 8192, std::array<Angle, 2>{{{.9, 1.3}, {-179.3, 14.}}}, selected);
    } else if (argc == 2 && !strcmp(argv[1], "smoke")) {
#ifdef RECEIVER_CELLS
        cost(gpu, sample(273, 139), 1, true, consumers);
#else
        cost(gpu, sample(273, 139), 1, true);
#endif
    } else if (argc == 2 && !strcmp(argv[1], "memory")) {
        requirements(gpu);
    } else if (argc == 4 && !strcmp(argv[1], "capture")) {
        auto f = scene(argv[2]);
        auto t = capture(gpu, f);
        compare(t);
        save(f, t, argv[3]);
    } else if (argc == 4 && (!strcmp(argv[1], "cost") || !strcmp(argv[1], "pair") ||
                             !strcmp(argv[1], "reverse"))) {
        int n = atoi(argv[3]);
        require(n >= 9 && n <= 360, "Invalid repetition count");
        constexpr Mode selected[]{stock, proposed};
        constexpr Mode reverse[]{proposed, stock};
        if (!strcmp(argv[1], "pair")) {
            cost(gpu, scene(argv[2]), n, false, selected);
        } else if (!strcmp(argv[1], "reverse")) {
            cost(gpu, scene(argv[2]), n, false, reverse);
        } else {
#ifdef RECEIVER_CELLS
            cost(gpu, scene(argv[2]), n, false, consumers);
#else
            cost(gpu, scene(argv[2]), n);
#endif
        }
    } else {
        throw std::runtime_error(
            "lab verify | long | smoke | memory | capture <terrain> <file> | physical/bilinear "
            "<terrain> <file> <N> | cost/pair/reverse <terrain> <N>");
    }
    return 0;
} catch (const std::exception &e) {

    fprintf(stderr, "shadow lab: %s\n", e.what());
    return 2;
}
