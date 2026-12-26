#include "plots_farms.hpp"
#include "views.hpp"
#include "png.hpp"
#include "contact.detail.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>

using namespace fly;
using Clock = std::chrono::steady_clock;

namespace plots_test {
plots::Farms *active{};
bool visible = true;
double cpu{};
uint32_t count{};

void draw(Renderer &renderer, VkCommandBuffer cmd, uint32_t frame, const Camera &camera,
          Frame *timer) {
    auto start = Clock::now();
    count = visible ? active->draw(cmd, frame, camera, renderer.hdr, renderer.depth) : 0;
    cpu = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
    measure(timer, "paddocks");
}
} // namespace plots_test

namespace {
struct Inspection {
    const char *label;
    double x, y, dx, dy, agl, fov;
    double sunDir = 193, sunHeight = 51;
};

constexpr Inspection locations[]{
    {"gate", 5738.40625, 3825.03125, -11, -6, 10, 49},
    {"open", 5534.0625, 3670.46875, 7., 10., 10., 53, 183, 42},
    {"store", 5560.375, 3950.9375, -11., 4., 10., 52},
    {"farm", 5464.9375, 3803.1875, 2., -17., 10., 58, 248., 29.},
    {"pasture", 5745.40625, 3776.71875, 18., 13., 10., 55, 234., 24.},
    {"coastal", 4034.40625, 2610.59375, -18., -7., 10., 60, 192., 47.},
    {"valley", 5533., 3522., -35., 4., 10., 58, 116., 19.},
    {"bales", 5607.1875, 4097.75, 35., 21., 17., 50, 313., 17.},
    {"overview", 5575., 3898., -78., 112., 75., 56},
    {"fitting", 5738.40625, 3825.03125, -3.7, -.5, 2.1, 52},
    {"wrapper", 5560.375, 3950.9375, -5., .7, 2.8, 49, 251., 39.},
    {"bracing", 5738.40625, 3825.03125, 5., 1.5, 2.8, 54, 6., 23.},
    {"strand", 5737.625, 3829.25, 1.3, .7, 1.34, 52, 18., 23.},
};

Camera at(const Terrain &field, const ContactLakes &lakes, const Inspection &test,
          double advance = 0) {
    contact::VertexCache query(field, {&lakes});
    Point centre{test.x, test.y, 0.};
    centre.z = contact::ground(field, centre, query) + .85;
    V3 flight = unit(V3{-test.dx, -test.dy, 0.});
    Point eye = centre + V3{test.dx, test.dy, 0.} + advance * flight;
    eye.z = contact::ground(field, eye, query) + test.agl;
    V3 direction = centre + advance * flight - eye;
    return {eye,
            orientation(std::atan2(direction.x, direction.y),
                        std::atan2(direction.z, std::hypot(direction.x, direction.y))),
            rad(test.fov)};
}

void summary(const char *label, std::vector<double> samples) {
    std::sort(samples.begin(), samples.end());
    auto q = [&](size_t n) { return samples[n * samples.size() / 100]; };
    printf("  %s  p10 %.3f  p50 %.3f  p95 %.3f  p99 %.3f\n", label, q(10), q(50), q(95), q(99));
}

double cost(const Times &r) {
    for (unsigned i = 0; i < r.count; ++i) {
        if (std::string_view(r.names[i]) == "paddocks") {
            return r.ms[i] * 1000.;
        }
    }
    throw std::runtime_error("No farm stage timestamp");
}

void benchmark(const Gpu &gpu, Renderer &renderer, const Terrain &field, Scene scene,
               const Inspection &site, int pairs) {
    Frames queue;
    queue.create(gpu);
    constexpr int skip = 24;
    std::vector<Times> rows(2 * (pairs + skip));
    std::vector<double> cpu, visible, pass, base, total;
    for (unsigned i = 0; i < rows.size(); ++i) {
        auto &frame = queue.slots[i % framesInFlight];
        frame.wait();
        if (i >= framesInFlight) {
            rows[i - framesInFlight] = frame.report;
        }
        const double time = double(std::max(0, int(i / 2) - skip)) / pairs;
        scene.camera = at(field, renderer.contactLakes, site, 38. * (time - .5));
        scene.time = .625 * time;
        plots_test::visible = ((i ^ (i / 2)) & 1) != 0;
        auto cmd = frame.begin();
        renderer.record(cmd, frame.index, field, scene, &frame);
        frame.submit();
        if (plots_test::visible && i / 2 >= skip) {
            cpu.push_back(plots_test::cpu);
            visible.push_back(plots_test::count);
        }
    }
    queue.drain();
    for (unsigned i = rows.size() - framesInFlight; i < rows.size(); ++i) {
        rows[i] = queue.slots[i % framesInFlight].report;
    }
    for (int p = skip; p < skip + pairs; ++p) {
        auto &without = rows[2 * p + (p & 1)];
        auto &with = rows[2 * p + 1 - (p & 1)];
        pass.push_back(cost(with));
        base.push_back(cost(without));
        total.push_back((with.total - without.total) * 1000.);
    }
    printf("%s %d AB/BA pairs, CPU/GPU µs\n", site.label, pairs);
    summary("visible", visible);
    summary("CPU", cpu);
    summary("GPU", pass);
    summary("empty", base);
    summary("delta", total);
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 3 || argc > 5) {
        throw std::runtime_error(
            "usage: plots-visit still|bench DIRECTORY [site|all [WIDTH|PAIRS]]");
    }
    bool still = std::string_view(argv[1]) == "still";
    std::filesystem::path dir = argv[2];
    std::string_view name = argc > 3 ? argv[3] : "all";
    int size = argc > 4 ? std::stoi(argv[4]) : still ? 1152 : 140;
    uint32_t width = still ? size : 1920;
    if ((still && (size < 256 || size > 4096)) || (!still && (size < 16 || size > 1000))) {
        throw std::runtime_error("Bad render size");
    }
    VkExtent2D extent{width, width * 9 / 16};
    Gpu gpu;
    gpu.open();
    Terrain field;
    auto view = reference("olden");
    field.load({&view.map, 1}, 1);
    Renderer renderer;
    renderer.create(gpu, field, extent);
    plots::Farms exhibition;
    plots_test::active = &exhibition;
    auto begin = Clock::now();
    exhibition.create(gpu, field, renderer.contactLakes,
                      uniform(renderer.uniforms, renderer.uniforms.size / framesInFlight),
                      renderer.shadow.field, renderer.clouds.shade, renderer.scatter,
                      renderer.through, renderer.clouds.view, renderer.depth,
                      ".cache/plots/olden.farms");
    printf("Loaded %zu farm objects, %zu bytes geometry, %zu instances, %.3f ms create\n",
           exhibition.objects.size(), size_t(exhibition.geometry.size),
           size_t(exhibition.records.size),
           std::chrono::duration<double, std::milli>(Clock::now() - begin).count());
    Buffer copy;
    if (still) {
        copy.create(gpu, 4ull * extent.width * extent.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                    true);
    }
    bool found = false;
    for (const auto &site : locations) {
        if (name != "all" && name != site.label) {
            continue;
        }
        found = true;
        auto scene = view.scene;
        scene.temporal = false;
        scene.density = 168;
        scene.light.sun = orientation(rad(site.sunDir), rad(site.sunHeight)).forward;
        scene.camera = at(field, renderer.contactLakes, site);
        if (!still) {
            benchmark(gpu, renderer, field, scene, site, size);
            continue;
        }
        for (bool active : {false, true}) {
            plots_test::visible = active;
            auto cmd = gpu.begin();
            renderer.record(cmd, 0, field, scene);
            renderer.final.readback(cmd, copy);
            gpu.finish(cmd);
            std::string out = std::string(site.label) + (active ? ".png" : "-control.png");
            savePng((dir / out).c_str(), extent, copy);
            printf("%s, %.1f m AGL, %u candidates", out.c_str(), site.agl, plots_test::count);
            if (active) {
                for (auto batch : exhibition.visible) {
                    printf(" %u", batch.count);
                }
            }
            printf("\n");
        }
    }
    if (!found) {
        throw std::runtime_error("Unknown site");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
