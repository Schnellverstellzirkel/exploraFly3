#include "buffer_dependency.hpp"
#include "pass.hpp"
#include "rotation.hpp"
#include "windscreen.hpp"
#include <cstdio>
#include <fstream>
#include <span>
#include <vector>

using namespace fly;

namespace survey {
#include "../../engine/traveler_sections.inc"
}

namespace {
V3 sample(std::span<const V3> points, double fraction) {
    double total = 0.;
    for (size_t i = 1; i < points.size(); i++) {
        total += length(points[i] - points[i - 1]);
    }
    double target = total * fraction;
    for (size_t i = 1; i < points.size(); i++) {
        auto step = points[i] - points[i - 1];
        double d = length(step);
        if (d > 0. && target <= d) {
            return points[i - 1] + step * (target / d);
        }
        target -= d;
    }
    return points.back();
}

struct Target {
    F4 point, normal;
};
} // namespace

int main() {
    Gpu gpu;
    gpu.open();
    Image pane;
    windscreen::prepare(gpu, pane, windscreen::traveler::support);
    std::ifstream path("assets/kerrville.track", std::ios::binary);
    std::array<float, 16> key;
    std::vector<F4> eyes;
    while (path.read(reinterpret_cast<char *>(key.data()), sizeof(key))) {
        auto relative = spin({key[6], key[8], -key[7]});
        eyes.push_back(pack(relative.inverse() * V3{-key[9], -key[11], key[10]}));
    }
    if (eyes.size() != 930 || path.gcount() != 0) {
        throw std::runtime_error("Incomplete probe track");
    }
    std::vector<Target> targets;
    for (int col = 0; col < 64; col++) {
        auto a = sample(survey::seal, col / 63.);
        auto b = sample(survey::seam, col / 63.);
        for (int row = 0; row < 32; row++) {
            V3 d = a + (b - a) * (row / 31.);
            d = d / d.y;
            V3 n = windscreen::traveler::support(d);
            targets.push_back({pack(d / dot(d, n)), pack(unit(n))});
        }
    }

    auto count = eyes.size() * targets.size();
    Buffer observers, samples, result;
    observers.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, eyes.data(),
                     sizeof(F4) * eyes.size());
    samples.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, targets.data(),
                   sizeof(Target) * targets.size());
    result.create(gpu, sizeof(F4) * count, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass probe;
    probe.compute(
        gpu, "windcheck.comp",
        {texture(pane, gpu.linear), storage(observers), storage(samples), storage(result)});
    auto cmd = gpu.begin();
    probe.bind(cmd, 0);
    vkCmdDispatch(cmd, (targets.size() + 63) / 64, eyes.size(), 1);
    bufferDependency(cmd, result, 0, result.size, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT,
                     VK_ACCESS_2_HOST_READ_BIT);
    gpu.finish(cmd);

    std::printf("%zu poses x %zu rays, %zu bytes of plane data\n", eyes.size(), targets.size(),
                size_t(pane.extent.width) * pane.extent.height * 8);
    auto values = std::span(static_cast<const F4 *>(result.ptr), count);
    auto report = [&](const char *name, float F4::*field, double scale) {
        std::vector<float> v;
        v.reserve(count);
        for (auto p : values) {
            auto x = p.*field;
            if (!(std::isfinite(x) && x >= 0. && p.w > .1f)) {
                throw std::runtime_error("Invalid windshield intersection");
            }
            v.push_back(x * scale);
        }
        std::sort(v.begin(), v.end());
        std::printf("%s median %.3f, p99 %.3f, worst %.3f\n", name, v[count / 2],
                    v[count * 99 / 100], v.back());
        return v[count * 99 / 100];
    };
    float fit = report("intersection (um)", &F4::x, 1e6);
    float turn = report("normal chord (mrad)", &F4::y, 1e3);
    float plain = report("uncorrected planes (um)", &F4::z, 1e6);
    return fit < 125.f && turn < 6.f && fit < plain * .25f ? 0 : 1;
}
