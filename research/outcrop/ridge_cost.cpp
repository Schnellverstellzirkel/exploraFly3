// Time the sun-space terrain cache separately from the downstream
// landscape shader, without allocating a render target for every pose.
#include "contact.lakes.hpp"
#include "frames.hpp"
#include "relief.hpp"
#include "resident_lakes.hpp"
#include "survey.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
using namespace fly;

namespace {
double quantile(std::vector<double> numbers, double q) {
    if (numbers.empty()) {
        return 0.;
    }
    std::sort(numbers.begin(), numbers.end());
    return numbers[std::lround((numbers.size() - 1) * q)];
}
} // namespace

int main(int argc, char **argv) try {
    if (argc > 3) {
        throw std::runtime_error("ridge-cost [steps] [m/frame]");
    }
    int steps = argc > 1 ? std::atoi(argv[1]) : 192;
    double travel = argc > 2 ? std::atof(argv[2]) : .75;
    if (steps < 12 || steps > 8192 || !std::isfinite(travel)) {
        return 2;
    }
    Gpu gpu;
    gpu.open();
    const char *path = "assets/olden.efh";
    Terrain field;
    field.load({&path, 1}, 1);
    ContactLakes guard;
    Image mask;
    std::vector<Lake> lakes;
    uploadLakes(gpu, mask, lakes, field, &guard);
    Survey cover;
    cover.read(field);
    cover.observed = readCrowns();
    Relief relief;
    relief.create(gpu, field, &mask, &cover, &guard);
    if (!relief.ridge.depth.view) {
        throw std::runtime_error("Enable EF3_OUTCROP for the measurement");
    }
    std::printf("Grade buffer %.2f MiB, base %.2f MiB\n", relief.grades.size / 1048576.,
                field.grades.payload().size_bytes() / 1048576.);
    Frames frames;
    frames.create(gpu);
    using Clock = std::chrono::steady_clock;
    const auto normal = orientation(rad(193.1), rad(51.4)).forward;
    struct Run {
        const char *name;
        Camera camera;
        V3 light;
    };
    Camera eye{{3081.481780365, 3641.04363005, 1008.22890728},
               orientation(rad(-16.75), rad(-14)),
               rad(50)};
    Run runs[] = {
        {"sun", eye, normal},
        {"graze", eye, orientation(rad(90), rad(13)).forward},
        {"quarry",
         {{6834.83131, 5677.19712, 642.43768},
          orientation(rad(-9.84566), rad(-15.65442), rad(-2.56694)),
          rad(5.74508)},
         normal},
        {"bank", {{4750., 4920., 535.}, orientation(rad(-12.55), rad(-17.78)), rad(40)}, normal},
        {"upland",
         {{5553.55, -175.47, 1158.94}, orientation(rad(82), rad(-9)), rad(47.39)},
         normal}};
    for (auto &run : runs) {
        std::vector<double> cpu, wall, bake, hit;
        // Force one full refresh for each path. Under pipelining, the
        // timestamps read by wait() belong to the previous use of that
        // slot. Drain the last submissions without measuring a warmup.
        relief.ridge.direction = {};
        double initialMs = 0.;
        int n = 0;
        constexpr int warmup = 4;
        for (int i = -warmup; i < steps + int(framesInFlight); ++i) {
            auto &frame = frames.slots[(i + warmup) % framesInFlight];
            frame.wait();
            int submitted = i - int(framesInFlight);
            if (submitted == -warmup) {
                initialMs = frame.report.total;
            }
            if (submitted >= 0) {
                double ms = frame.report.total;
                if (frame.report.count && std::string_view(frame.report.names[0]) == "bake") {
                    bake.push_back(ms);
                } else {
                    hit.push_back(ms);
                }
                wall.push_back(ms);
            }
            if (i >= steps) {
                continue;
            }
            auto cmd = frame.begin();
            auto c = run.camera;
            c.eye += c.axes.right * (travel * i);
            auto start = Clock::now();
            RidgeFrame p{};
            bool stored =
                relief.ridge.update(cmd, frame.index, field, relief.tiles, c, 1.6, run.light,
                                    relief.outcrop, relief.instances, relief.indices, p);
            if (i >= 0) {
                n += stored;
                cpu.push_back(
                    std::chrono::duration<double, std::micro>(Clock::now() - start).count());
            }
            frame.mark(stored ? "bake" : "hit");
            frame.submit();
        }
        frames.drain();
        double mean = 0;
        for (auto q : wall) {
            mean += q;
        }
        std::printf("%s %d/%d frames updated. CPU %.1f/%.1f us, GPU mean %.4f, p99 %.3f, "
                    "bake median %.3f max %.3f, reuse %.4f, first %.3f ms\n",
                    run.name, n, steps, quantile(cpu, .5), quantile(cpu, .99), mean / wall.size(),
                    quantile(wall, .99), quantile(bake, .5), quantile(bake, 1.), quantile(hit, .5),
                    initialMs);
    }
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
