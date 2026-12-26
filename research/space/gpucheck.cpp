#include "visibility.hpp"
#include "frames.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <random>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
constexpr int groupSize = 128;
constexpr double aspect = 16. / 9;

struct Site {
    std::int32_t pageX, pageY;
    std::uint32_t xy;
    float z;
};

struct Parameters {
    Lens lens;
    PageEye eye, cell;
    F4 absoluteXY;
};

struct Result {
    F4 relative, clip, localClip, absoluteClip;
};

static_assert(sizeof(Site) == 16 && sizeof(Parameters) == 112 && sizeof(Result) == 64);

Parameters parameters(Point origin, const Camera &c) {
    const auto d = c.eye - origin;
    const auto x = int(std::floor(d.x / pageMetres)), y = int(std::floor(d.y / pageMetres));
    const PageEye cell{x, y, float(pageMetres * x - d.x), float(pageMetres * y - d.y)};
    return {c.lens(aspect),
            pageEye(origin, c.eye),
            cell,
            {float(origin.x), float(origin.y), float(c.eye.x), float(c.eye.y)}};
}

int code(int page, std::uint32_t low) {
    return page * 65536 + int(low & 65535u);
}

struct Sample {
    V3 ideal, stored;
    int band;
};

Site site(Point origin, const Camera &c, V3 p, Sample &sample) {
    const auto local = (c.eye + p) - origin;
    const int x = int(std::floor(local.x * 512.)), y = int(std::floor(local.y * 512.));
    const float z = float(p.z);
    const auto bits = (std::uint32_t(x) & 65535u) | (std::uint32_t(y) << 16);
    sample.ideal = p;
    sample.stored = {double(static_cast<long double>(origin.x) - c.eye.x + (x + .5L) / 512.),
                     double(static_cast<long double>(origin.y) - c.eye.y + (y + .5L) / 512.), z};
    return {x >> 16, y >> 16, bits, z};
}

struct Errors {
    double sum{}, max{};
    size_t n{};

    void add(double u, double v) {
        const double sq = u * u + v * v;
        if (!std::isfinite(sq)) {
            throw std::runtime_error("nonfinite projected point");
        }
        sum += sq;
        max = std::max(max, std::sqrt(sq));
        ++n;
    }

    void print() const { std::printf(",%.9g,%.9g", std::sqrt(sum / n), max); }
};

struct Totals {
    Errors jitter, local, world, storage;

    void add(const Camera &c, Sample s, Result r) {
        const double ty = std::tan(c.verticalFov / 2.);
        const auto xy = [&](V3 p) {
            const auto v = c.axes.local(p);
            return V3{v.x / (v.y * ty * aspect) - c.offsetX, -v.z / (v.y * ty) - c.offsetY, 0};
        };
        const auto truth = xy(s.stored);
        auto error = [&](Errors &e, F4 clip) {
            e.add(1920. * (clip.x / clip.w - truth.x), 1080. * (clip.y / clip.w - truth.y));
        };
        error(jitter, r.clip);
        error(local, r.localClip);
        error(world, r.absoluteClip);
        const auto ideal = xy(s.ideal);
        storage.add(1920. * (truth.x - ideal.x), 1080. * (truth.y - ideal.y));
    }

    void print(int band) const {
        std::printf("%d,%zu", band, jitter.n);
        jitter.print();
        local.print();
        world.print();
        storage.print();
        std::printf("\n");
    }
};

void hostRead(VkCommandBuffer cmd) {
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    b.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
}

void accuracy(const Gpu &gpu) {
    constexpr size_t n = 1 << 16;
    Buffer input, output;
    input.create(gpu, n * sizeof(Site), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    output.create(gpu, n * sizeof(Result), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass pass;
    pass.compute(gpu, "pagebench0.comp", {storage(input), storage(output)}, sizeof(Parameters));
    auto *src = static_cast<Site *>(input.ptr);
    auto *dst = static_cast<const Result *>(output.ptr);
    std::array<Totals, 5> bins{};
    std::mt19937_64 rnd(0x24fddb);
    const auto random = [&]() { return double(rnd() >> 11) * 0x1p-53; };
    std::vector<Sample> samples(n);
    for (int j = 0; j < 12; ++j) {
        const Point origin = j % 2 ? Point{0., 0., 0.} : Point{-500000., -500000., 0.};
        Camera c{{(j % 3 - 1) * 480000. + .123456789, (j % 4 - 2) * 221001. - .00000008, 95.},
                 orientation(j * 1.553, (j % 5 - 2) * pi / 4, j * .512),
                 rad(56)};
        c.offsetX = (random() - .5) / 1920;
        c.offsetY = (random() - .5) / 1080;
        const auto p = parameters(origin, c);
        const auto ty = std::tan(c.verticalFov * .5);
        for (size_t i = 0; i < n; ++i) {
            const double depth = .11 * std::pow(75000., random());
            const V3 pinhole{aspect * ty * (random() * 1.94 - .97), 1.,
                             ty * (random() * 1.94 - .97)};
            src[i] = site(origin, c, c.axes.world(pinhole * depth), samples[i]);
            samples[i].band = int(std::log10(depth) + 1.);
        }
        const auto cmd = gpu.begin();
        pass.bind(cmd, 0, &p);
        vkCmdDispatch(cmd, n / groupSize, 1, 1);
        hostRead(cmd);
        gpu.finish(cmd);
        for (size_t i = 0; i < n; ++i) {
            const auto &s = src[i];
            const float dx = float(code(s.pageX, s.xy) - p.eye.x) / 512.f + p.eye.dx;
            const float dy = float(code(s.pageY, s.xy >> 16) - p.eye.y) / 512.f + p.eye.dy;
            const auto &r = dst[i];
            if (r.relative.x != dx || r.relative.y != dy) {
                throw std::runtime_error("page shader differs from CPU");
            }
            bins.at(samples[i].band).add(c, samples[i], r);
        }
    }
    std::puts("band,points,pivot_rms,pivot_max,page_rms,page_max,world_rms,world_max,storage_rms,"
              "storage_max");
    for (int i = 0; i < 5; ++i) {
        bins[i].print(i);
        if (bins[i].jitter.max > .003) {
            throw std::runtime_error("camera projection precision regression");
        }
    }
}

void benchmark(const Gpu &gpu) {
    if (!gpu.timerBits) {
        throw std::runtime_error("GPU timestamps unavailable");
    }
    constexpr size_t n = 1 << 20;
    std::vector<Site> data(n);
    std::mt19937_64 rnd(0x639f27);
    const Point origin{-500000., -500000., 0.};
    const Camera c{{480000.1234567, -471019.0345121, 212.123}, orientation(3., .5, .4)};
    const auto p = parameters(origin, c);
    int dx = 0, dy = 0;
    for (size_t i = 0; i < n; ++i) {
        if (i % 256 == 0) {
            dx = int(rnd() % 55) - 27;
            dy = int(rnd() % 55) - 27;
        }
        data[i] = {p.cell.x + dx, p.cell.y + dy, std::uint32_t(rnd()),
                   float(rnd() % 4096) / 16.f - 100.f};
    }
    Buffer input, output;
    input.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, data.data(), n * sizeof(Site));
    output.create(gpu, n * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    Pass methods[3];
    constexpr const char *files[]{"pagebench1.comp", "pagebench2.comp", "pagebench3.comp"};
    for (int i = 0; i < 3; ++i) {
        methods[i].compute(gpu, files[i], {storage(input), storage(output)}, sizeof(Parameters));
    }
    Frame f;
    f.create(gpu, 0);
    std::array<int, 3> order{0, 1, 2};
    std::vector<double> times[3];
    for (int i = -15; i < 65; ++i) {
        std::shuffle(order.begin(), order.end(), rnd);
        for (int m : order) {
            const auto cmd = f.begin();
            methods[m].bind(cmd, 0, &p);
            vkCmdDispatch(cmd, n / groupSize, 1, 1);
            f.mark("projection");
            f.submit();
            f.wait();
            if (i >= 0) {
                times[m].push_back(f.report.ms[0] * 1000.);
            }
        }
    }
    std::puts("method,points,passes,p10_us,p50_us,p90_us");
    for (int i = 0; i < 3; ++i) {
        auto &v = times[i];
        std::sort(v.begin(), v.end());
        std::printf("%s,%zu,%zu,%.4f,%.4f,%.4f\n", files[i], n, v.size(), v[6], v[32], v[57]);
    }
}
} // namespace

int main(int argc, char **argv) try {
    Gpu gpu;
    gpu.open();
    if (argc > 1 && std::strcmp(argv[1], "--bench") == 0) {
        benchmark(gpu);
    } else {
        accuracy(gpu);
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
